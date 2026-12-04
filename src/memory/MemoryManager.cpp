#include "prometheus/memory/MemoryManager.hpp"
#include "prometheus/memory/EvolutionEngine.hpp"
#include <sqlite3.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace prometheus::memory {

namespace {

const char* kCreateSchemaV2 = R"SQL(
    CREATE TABLE IF NOT EXISTS schema_version (
        version INTEGER NOT NULL
    );

    CREATE TABLE IF NOT EXISTS organism (
        id              INTEGER PRIMARY KEY CHECK (id = 1),
        lineage_id      INTEGER NOT NULL DEFAULT 1,
        generation      INTEGER NOT NULL DEFAULT 1,
        archetype       INTEGER NOT NULL DEFAULT 0,
        age_seconds     REAL    NOT NULL DEFAULT 0.0,
        total_rebirths  INTEGER NOT NULL DEFAULT 0
    );

    CREATE TABLE IF NOT EXISTS physiology_checkpoint (
        id                   INTEGER PRIMARY KEY CHECK (id = 1),
        timestamp_s          INTEGER NOT NULL,
        energy_reserve       REAL    NOT NULL,
        stamina              REAL    NOT NULL,
        fatigue              REAL    NOT NULL,
        arousal              REAL    NOT NULL,
        allostatic_load      REAL    NOT NULL,
        integrity            REAL    NOT NULL,
        behaviour            INTEGER NOT NULL,
        dwell_time_s         REAL    NOT NULL,
        fatal_collapse_dwell REAL    NOT NULL
    );

    CREATE TABLE IF NOT EXISTS morphology_state (
        id          INTEGER PRIMARY KEY CHECK (id = 1),
        hypertrophy REAL    NOT NULL,
        resilience  REAL    NOT NULL
    );

    CREATE TABLE IF NOT EXISTS trait_profile (
        id          INTEGER PRIMARY KEY CHECK (id = 1),
        muscularity REAL    NOT NULL,
        hardiness   REAL    NOT NULL,
        efficiency  REAL    NOT NULL,
        sensitivity REAL    NOT NULL
    );

    CREATE TABLE IF NOT EXISTS context_baselines (
        context_id      INTEGER PRIMARY KEY,
        baseline_cpu    REAL    NOT NULL,
        baseline_ram    REAL    NOT NULL,
        expectancy_ewma REAL    NOT NULL,
        exposure_count  INTEGER NOT NULL
    );

    CREATE TABLE IF NOT EXISTS episodes (
        slot_index      INTEGER PRIMARY KEY CHECK (slot_index >= 0 AND slot_index < 256),
        timestamp_s     INTEGER NOT NULL,
        context_id      INTEGER NOT NULL,
        behaviour       INTEGER NOT NULL,
        duration_s      REAL    NOT NULL,
        avg_kinetic     REAL    NOT NULL,
        peak_threat     REAL    NOT NULL,
        energy_delta    REAL    NOT NULL,
        integrity_delta REAL    NOT NULL,
        outcome_score   REAL    NOT NULL
    );

    CREATE TABLE IF NOT EXISTS lineage_archive (
        generation        INTEGER PRIMARY KEY,
        ended_epoch_s     INTEGER NOT NULL,
        lifespan_s        REAL    NOT NULL,
        cause_of_death    TEXT    NOT NULL,
        final_hypertrophy REAL    NOT NULL,
        final_resilience  REAL    NOT NULL,
        muscularity       REAL    NOT NULL,
        hardiness         REAL    NOT NULL,
        efficiency        REAL    NOT NULL,
        sensitivity       REAL    NOT NULL
    );

    CREATE TABLE IF NOT EXISTS events (
        id          INTEGER PRIMARY KEY AUTOINCREMENT,
        timestamp   INTEGER NOT NULL,
        event_type  TEXT    NOT NULL,
        description TEXT
    );
)SQL";

const char* kTriggerNames[] = {
    "DormancyEntry",
    "DormancyExit",
    "BehaviourTransition",
    "Periodic",
    "CleanShutdown",
    "CellularRebirth"
};

float safeClamp(float v, float lo, float hi, float fallback) noexcept {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

double safeClampD(double v, double lo, double hi, double fallback) noexcept {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

int64_t steadyEpochSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

struct MemoryManager::Impl {
    sqlite3*    db{nullptr};
    std::string dbPath;
};

MemoryManager::MemoryManager(const std::string& dbPath)
    : impl_(std::make_unique<Impl>())
{
    impl_->dbPath = dbPath;
    openDatabase();
}

MemoryManager::~MemoryManager() { close(); }

void MemoryManager::openDatabase() {
    const int rc = sqlite3_open(impl_->dbPath.c_str(), &impl_->db);
    if (rc != SQLITE_OK) {
        if (impl_->db) {
            sqlite3_close(impl_->db);
            impl_->db = nullptr;
        }
        schemaVersion_ = 0;
        return;
    }

    sqlite3_exec(impl_->db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(impl_->db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);

    // Probe existing schema_version if table exists
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(impl_->db, "SELECT version FROM schema_version LIMIT 1;", -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            schemaVersion_ = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    createSchemaV2();
    migrateFromV1IfNeeded();
}

void MemoryManager::createSchemaV2() {
    if (!impl_->db) return;

    char* errMsg = nullptr;
    if (sqlite3_exec(impl_->db, kCreateSchemaV2, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        if (errMsg) sqlite3_free(errMsg);
        sqlite3_close(impl_->db);
        impl_->db = nullptr;
        schemaVersion_ = 0;
        return;
    }

    if (schemaVersion_ == 0) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(impl_->db, "INSERT INTO schema_version (version) VALUES (?);", -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, kSchemaVersion);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            schemaVersion_ = kSchemaVersion;
        }
    }

    // Recover next episode ring slot
    sqlite3_stmt* epStmt = nullptr;
    if (sqlite3_prepare_v2(impl_->db, "SELECT COUNT(*), COALESCE(MAX(slot_index), -1) FROM episodes;", -1, &epStmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(epStmt) == SQLITE_ROW) {
            const int cnt = sqlite3_column_int(epStmt, 0);
            const int maxSlot = sqlite3_column_int(epStmt, 1);
            nextEpisodeSlot_ = (cnt == 0) ? 0u : static_cast<uint32_t>((maxSlot + 1) % 256);
        }
        sqlite3_finalize(epStmt);
    }
}

void MemoryManager::migrateFromV1IfNeeded() {
    if (!impl_->db || schemaVersion_ != 1) return;

    sqlite3_exec(impl_->db, "BEGIN IMMEDIATE TRANSACTION;", nullptr, nullptr, nullptr);

    // Migrate v1 checkpoints row -> v2 physiology_checkpoint if present and v2 empty
    sqlite3_stmt* v1Stmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT timestamp, energy, health, stress, dwell_time FROM checkpoints WHERE id = 1;",
            -1, &v1Stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(v1Stmt) == SQLITE_ROW) {
            const int64_t ts     = sqlite3_column_int64(v1Stmt, 0);
            const double energy  = safeClampD(sqlite3_column_double(v1Stmt, 1), 0.0, 1.0, 0.85);
            const double health  = safeClampD(sqlite3_column_double(v1Stmt, 2), 0.0, 1.0, 1.0);
            const double stress  = safeClampD(sqlite3_column_double(v1Stmt, 3), 0.0, 1.0, 0.0);
            const double dwell   = safeClampD(sqlite3_column_double(v1Stmt, 4), 0.0, 315360000.0, 0.0);

            sqlite3_stmt* ins = nullptr;
            if (sqlite3_prepare_v2(
                    impl_->db,
                    "INSERT OR IGNORE INTO physiology_checkpoint "
                    "(id, timestamp_s, energy_reserve, stamina, fatigue, arousal, allostatic_load, integrity, behaviour, dwell_time_s, fatal_collapse_dwell) "
                    "VALUES (1, ?, ?, 1.0, 0.0, 0.2, ?, ?, 4, ?, 0.0);",
                    -1, &ins, nullptr) == SQLITE_OK) {
                sqlite3_bind_int64(ins, 1, ts);
                sqlite3_bind_double(ins, 2, energy);
                sqlite3_bind_double(ins, 3, stress);
                sqlite3_bind_double(ins, 4, health);
                sqlite3_bind_double(ins, 5, dwell);
                sqlite3_step(ins);
                sqlite3_finalize(ins);
            }
        }
        sqlite3_finalize(v1Stmt);
    }

    sqlite3_stmt* verStmt = nullptr;
    if (sqlite3_prepare_v2(impl_->db, "UPDATE schema_version SET version = ?;", -1, &verStmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(verStmt, 1, kSchemaVersion);
        if (sqlite3_step(verStmt) == SQLITE_DONE) {
            schemaVersion_ = kSchemaVersion;
        }
        sqlite3_finalize(verStmt);
    }

    sqlite3_exec(impl_->db, "COMMIT;", nullptr, nullptr, nullptr);
}

void MemoryManager::close() {
    if (impl_->db) {
        sqlite3_close(impl_->db);
        impl_->db = nullptr;
    }
}

LoadResult MemoryManager::loadCheckpoint() {
    LoadResult res{};
    res.schemaVersion   = schemaVersion_;
    res.nextEpisodeSlot = nextEpisodeSlot_;

    if (!impl_->db) {
        res.corrupted = true;
        return res;
    }

    // 1. Load physiology checkpoint
    sqlite3_stmt* physStmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT energy_reserve, stamina, fatigue, arousal, allostatic_load, integrity, "
            "behaviour, dwell_time_s, fatal_collapse_dwell FROM physiology_checkpoint WHERE id = 1;",
            -1, &physStmt, nullptr) != SQLITE_OK) {
        res.corrupted = true;
        if (physStmt) sqlite3_finalize(physStmt);
        return res;
    }

    if (sqlite3_step(physStmt) == SQLITE_ROW) {
        res.state.physiology.energy_reserve  = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 0)), 0.0f, 1.0f, 0.85f);
        res.state.physiology.stamina         = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 1)), 0.0f, 1.0f, 1.0f);
        res.state.physiology.fatigue         = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 2)), 0.0f, 1.0f, 0.0f);
        res.state.physiology.arousal         = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 3)), 0.0f, 1.0f, 0.2f);
        res.state.physiology.allostatic_load = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 4)), 0.0f, 1.0f, 0.0f);
        res.state.physiology.integrity       = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 5)), 0.0f, 1.0f, 1.0f);

        const int beh = sqlite3_column_int(physStmt, 6);
        res.state.current_behaviour = (beh >= 0 && beh <= static_cast<int>(common::Behaviour::Overdrive))
            ? static_cast<common::Behaviour>(beh) : common::Behaviour::Idle;
        res.state.dwell_time_seconds = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 7)), 0.0f, 315360000.0f, 0.0f);
        res.state.fatal_collapse_dwell_seconds = safeClamp(static_cast<float>(sqlite3_column_double(physStmt, 8)), 0.0f, 315360000.0f, 0.0f);
        res.found = true;
    }
    sqlite3_finalize(physStmt);

    if (!res.found) return res;

    // 2. Load lineage identity
    sqlite3_stmt* orgStmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT lineage_id, generation, archetype, age_seconds, total_rebirths FROM organism WHERE id = 1;",
            -1, &orgStmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(orgStmt) == SQLITE_ROW) {
            res.state.lineage_id = static_cast<uint64_t>(std::max<int64_t>(1, sqlite3_column_int64(orgStmt, 0)));
            res.state.generation = static_cast<uint32_t>(std::max(1, sqlite3_column_int(orgStmt, 1)));
            const int arch = sqlite3_column_int(orgStmt, 2);
            res.state.archetype = (arch >= 0 && arch <= 2)
                ? static_cast<common::BodyArchetype>(arch) : common::BodyArchetype::Quadruped;
            res.state.age_seconds = std::max(0.0, sqlite3_column_double(orgStmt, 3));
            if (!std::isfinite(res.state.age_seconds)) res.state.age_seconds = 0.0;
            res.state.total_rebirths = static_cast<uint32_t>(std::max(0, sqlite3_column_int(orgStmt, 4)));
        }
        sqlite3_finalize(orgStmt);
    }

    // 3. Load slow morphology
    sqlite3_stmt* morphStmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT hypertrophy, resilience FROM morphology_state WHERE id = 1;",
            -1, &morphStmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(morphStmt) == SQLITE_ROW) {
            res.state.morphology.hypertrophy = safeClamp(static_cast<float>(sqlite3_column_double(morphStmt, 0)), 0.0f, 1.0f, 0.2f);
            res.state.morphology.resilience  = safeClamp(static_cast<float>(sqlite3_column_double(morphStmt, 1)), 0.0f, 1.0f, 0.1f);
        }
        sqlite3_finalize(morphStmt);
    }

    // 4. Load constrained trait profile
    sqlite3_stmt* traitStmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT muscularity, hardiness, efficiency, sensitivity FROM trait_profile WHERE id = 1;",
            -1, &traitStmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(traitStmt) == SQLITE_ROW) {
            res.state.traits.muscularity = static_cast<float>(sqlite3_column_double(traitStmt, 0));
            res.state.traits.hardiness   = static_cast<float>(sqlite3_column_double(traitStmt, 1));
            res.state.traits.efficiency  = static_cast<float>(sqlite3_column_double(traitStmt, 2));
            res.state.traits.sensitivity = static_cast<float>(sqlite3_column_double(traitStmt, 3));
            EvolutionEngine::normalizeTraitProfile(res.state.traits);
        }
        sqlite3_finalize(traitStmt);
    }

    // 5. Load context baselines & expectancies
    sqlite3_stmt* ctxStmt = nullptr;
    if (sqlite3_prepare_v2(
            impl_->db,
            "SELECT context_id, baseline_cpu, baseline_ram, expectancy_ewma, exposure_count FROM context_baselines;",
            -1, &ctxStmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(ctxStmt) == SQLITE_ROW) {
            const int cid = sqlite3_column_int(ctxStmt, 0);
            if (cid >= 0 && cid < static_cast<int>(common::ContextMemoryTable::kContextCount)) {
                auto& entry = res.contextTable.entries[static_cast<std::size_t>(cid)];
                entry.baseline_cpu    = safeClamp(static_cast<float>(sqlite3_column_double(ctxStmt, 1)), 0.0f, 1.0f, 0.25f);
                entry.baseline_ram    = safeClamp(static_cast<float>(sqlite3_column_double(ctxStmt, 2)), 0.0f, 1.0f, 0.40f);
                entry.expectancy_ewma = safeClamp(static_cast<float>(sqlite3_column_double(ctxStmt, 3)), -1.0f, 1.0f, 0.0f);
                entry.exposure_count  = static_cast<uint32_t>(std::max(0, sqlite3_column_int(ctxStmt, 4)));
            }
        }
        sqlite3_finalize(ctxStmt);
    }

    return res;
}

void MemoryManager::saveCheckpoint(
    const common::OrganismState& state,
    SaveTrigger trigger,
    const common::ContextMemoryTable* contextTable,
    const common::EpisodeSummary* completedEpisode,
    const common::LineageArchiveRecord* rebirthRecord)
{
    if (!impl_->db) return;

    const int64_t epoch = steadyEpochSeconds();
    common::TraitProfile safeTraits = state.traits;
    EvolutionEngine::normalizeTraitProfile(safeTraits);

    sqlite3_exec(impl_->db, "BEGIN IMMEDIATE TRANSACTION;", nullptr, nullptr, nullptr);

    // 1. Organism identity
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO organism (id, lineage_id, generation, archetype, age_seconds, total_rebirths) "
                "VALUES (1, ?, ?, ?, ?, ?);",
                -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
            if (stmt) sqlite3_finalize(stmt);
            return;
        }
        sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(state.lineage_id));
        sqlite3_bind_int(stmt, 2, static_cast<int>(state.generation));
        sqlite3_bind_int(stmt, 3, static_cast<int>(state.archetype));
        sqlite3_bind_double(stmt, 4, safeClampD(state.age_seconds, 0.0, 1e11, 0.0));
        sqlite3_bind_int(stmt, 5, static_cast<int>(state.total_rebirths));
        const int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
            sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return;
        }
    }

    // 2. Physiology checkpoint
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO physiology_checkpoint "
                "(id, timestamp_s, energy_reserve, stamina, fatigue, arousal, allostatic_load, integrity, behaviour, dwell_time_s, fatal_collapse_dwell) "
                "VALUES (1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);",
                -1, &stmt, nullptr) != SQLITE_OK) {
            sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
            if (stmt) sqlite3_finalize(stmt);
            return;
        }
        const auto& p = state.physiology;
        sqlite3_bind_int64(stmt, 1, epoch);
        sqlite3_bind_double(stmt, 2, safeClamp(p.energy_reserve, 0.0f, 1.0f, 0.85f));
        sqlite3_bind_double(stmt, 3, safeClamp(p.stamina, 0.0f, 1.0f, 1.0f));
        sqlite3_bind_double(stmt, 4, safeClamp(p.fatigue, 0.0f, 1.0f, 0.0f));
        sqlite3_bind_double(stmt, 5, safeClamp(p.arousal, 0.0f, 1.0f, 0.2f));
        sqlite3_bind_double(stmt, 6, safeClamp(p.allostatic_load, 0.0f, 1.0f, 0.0f));
        sqlite3_bind_double(stmt, 7, safeClamp(p.integrity, 0.0f, 1.0f, 1.0f));
        sqlite3_bind_int(stmt, 8, static_cast<int>(state.current_behaviour));
        sqlite3_bind_double(stmt, 9, safeClamp(state.dwell_time_seconds, 0.0f, 315360000.0f, 0.0f));
        sqlite3_bind_double(stmt, 10, safeClamp(state.fatal_collapse_dwell_seconds, 0.0f, 315360000.0f, 0.0f));
        const int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
            sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return;
        }
    }

    // 3. Morphology state
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO morphology_state (id, hypertrophy, resilience) VALUES (1, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_double(stmt, 1, safeClamp(state.morphology.hypertrophy, 0.0f, 1.0f, 0.2f));
            sqlite3_bind_double(stmt, 2, safeClamp(state.morphology.resilience, 0.0f, 1.0f, 0.1f));
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    // 4. Trait profile
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO trait_profile (id, muscularity, hardiness, efficiency, sensitivity) VALUES (1, ?, ?, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_double(stmt, 1, safeTraits.muscularity);
            sqlite3_bind_double(stmt, 2, safeTraits.hardiness);
            sqlite3_bind_double(stmt, 3, safeTraits.efficiency);
            sqlite3_bind_double(stmt, 4, safeTraits.sensitivity);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    // 5. Context baselines & expectancies
    if (contextTable) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO context_baselines "
                "(context_id, baseline_cpu, baseline_ram, expectancy_ewma, exposure_count) "
                "VALUES (?, ?, ?, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            for (std::size_t idx = 0; idx < common::ContextMemoryTable::kContextCount; ++idx) {
                const auto& e = contextTable->entries[idx];
                sqlite3_reset(stmt);
                sqlite3_bind_int(stmt, 1, static_cast<int>(idx));
                sqlite3_bind_double(stmt, 2, safeClamp(e.baseline_cpu, 0.0f, 1.0f, 0.25f));
                sqlite3_bind_double(stmt, 3, safeClamp(e.baseline_ram, 0.0f, 1.0f, 0.40f));
                sqlite3_bind_double(stmt, 4, safeClamp(e.expectancy_ewma, -1.0f, 1.0f, 0.0f));
                sqlite3_bind_int(stmt, 5, static_cast<int>(e.exposure_count));
                sqlite3_step(stmt);
            }
            sqlite3_finalize(stmt);
        }
    }

    // 6. Optional completed episode into 256-entry ring buffer
    if (completedEpisode) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO episodes "
                "(slot_index, timestamp_s, context_id, behaviour, duration_s, avg_kinetic, peak_threat, energy_delta, integrity_delta, outcome_score) "
                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, static_cast<int>(nextEpisodeSlot_ % 256u));
            sqlite3_bind_int64(stmt, 2, completedEpisode->timestamp_s);
            sqlite3_bind_int(stmt, 3, static_cast<int>(completedEpisode->context));
            sqlite3_bind_int(stmt, 4, static_cast<int>(completedEpisode->behaviour));
            sqlite3_bind_double(stmt, 5, safeClamp(completedEpisode->duration_s, 0.0f, 86400.0f, 0.0f));
            sqlite3_bind_double(stmt, 6, safeClamp(completedEpisode->avg_kinetic, 0.0f, 1.0f, 0.0f));
            sqlite3_bind_double(stmt, 7, safeClamp(completedEpisode->peak_threat, 0.0f, 1.0f, 0.0f));
            sqlite3_bind_double(stmt, 8, safeClamp(completedEpisode->energy_delta, -1.0f, 1.0f, 0.0f));
            sqlite3_bind_double(stmt, 9, safeClamp(completedEpisode->integrity_delta, -1.0f, 1.0f, 0.0f));
            sqlite3_bind_double(stmt, 10, safeClamp(completedEpisode->outcome_score, -1.0f, 1.0f, 0.0f));
            if (sqlite3_step(stmt) == SQLITE_DONE) {
                nextEpisodeSlot_ = (nextEpisodeSlot_ + 1u) % 256u;
            }
            sqlite3_finalize(stmt);
        }
    }

    // 7. Optional LineageArchive on Cellular Rebirth
    if (rebirthRecord) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT OR REPLACE INTO lineage_archive "
                "(generation, ended_epoch_s, lifespan_s, cause_of_death, final_hypertrophy, final_resilience, "
                "muscularity, hardiness, efficiency, sensitivity) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            common::TraitProfile rt = rebirthRecord->final_traits;
            EvolutionEngine::normalizeTraitProfile(rt);
            sqlite3_bind_int(stmt, 1, static_cast<int>(rebirthRecord->generation));
            sqlite3_bind_int64(stmt, 2, rebirthRecord->ended_epoch_s);
            sqlite3_bind_double(stmt, 3, safeClampD(rebirthRecord->lifespan_s, 0.0, 1e11, 0.0));
            sqlite3_bind_text(stmt, 4, rebirthRecord->cause_of_death ? rebirthRecord->cause_of_death : "FatalCollapse", -1, SQLITE_TRANSIENT);
            sqlite3_bind_double(stmt, 5, safeClamp(rebirthRecord->final_hypertrophy, 0.0f, 1.0f, 0.2f));
            sqlite3_bind_double(stmt, 6, safeClamp(rebirthRecord->final_resilience, 0.0f, 1.0f, 0.1f));
            sqlite3_bind_double(stmt, 7, rt.muscularity);
            sqlite3_bind_double(stmt, 8, rt.hardiness);
            sqlite3_bind_double(stmt, 9, rt.efficiency);
            sqlite3_bind_double(stmt, 10, rt.sensitivity);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    // 8. Bounded events log (pruned to last 512 rows)
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                impl_->db,
                "INSERT INTO events (timestamp, event_type, description) VALUES (?, ?, ?);",
                -1, &stmt, nullptr) == SQLITE_OK) {
            const int idx = static_cast<int>(trigger);
            const char* name = (idx >= 0 && idx < 6) ? kTriggerNames[idx] : "Unknown";
            sqlite3_bind_int64(stmt, 1, epoch);
            sqlite3_bind_text(stmt, 2, name, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 3, nullptr, -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
        sqlite3_exec(
            impl_->db,
            "DELETE FROM events WHERE id NOT IN (SELECT id FROM events ORDER BY id DESC LIMIT 512);",
            nullptr, nullptr, nullptr);
    }

    sqlite3_exec(impl_->db, "COMMIT;", nullptr, nullptr, nullptr);
}

uint32_t MemoryManager::episodeCount() const noexcept {
    if (!impl_->db) return 0;
    sqlite3_stmt* stmt = nullptr;
    uint32_t count = 0;
    if (sqlite3_prepare_v2(impl_->db, "SELECT COUNT(*) FROM episodes;", -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = static_cast<uint32_t>(std::max(0, sqlite3_column_int(stmt, 0)));
        }
        sqlite3_finalize(stmt);
    }
    return count;
}

uint32_t MemoryManager::lineageArchiveCount() const noexcept {
    if (!impl_->db) return 0;
    sqlite3_stmt* stmt = nullptr;
    uint32_t count = 0;
    if (sqlite3_prepare_v2(impl_->db, "SELECT COUNT(*) FROM lineage_archive;", -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = static_cast<uint32_t>(std::max(0, sqlite3_column_int(stmt, 0)));
        }
        sqlite3_finalize(stmt);
    }
    return count;
}

} // namespace prometheus::memory
