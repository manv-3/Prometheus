#include "gtest/gtest.h"
#include "prometheus/biology/BiologyEngine.hpp"
#include "prometheus/brain/BehaviourArbiter.hpp"
#include "prometheus/brain/EcologicalClassifier.hpp"
#include "prometheus/memory/EvolutionEngine.hpp"
#include "prometheus/memory/MemoryManager.hpp"
#include "prometheus/metabolism/Metabolism.hpp"
#include <sqlite3.h>
#include <cmath>
#include <cstdio>

using namespace prometheus::common;
using prometheus::biology::BiologyEngine;
using prometheus::brain::ActiveEmergencies;
using prometheus::brain::BehaviourArbiter;
using prometheus::brain::EcologicalClassifier;
using prometheus::memory::EvolutionConfig;
using prometheus::memory::EvolutionEngine;
using prometheus::memory::MemoryManager;
using prometheus::memory::SaveTrigger;
using prometheus::metabolism::Metabolism;

namespace {

std::string tempDbPath(const char* suffix) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), "prometheus_v2_test_%s_%d.db", suffix, rand());
    return buf;
}

void removeDb(const std::string& path) {
    std::remove(path.c_str());
    std::remove((path + "-wal").c_str());
    std::remove((path + "-shm").c_str());
}

} // namespace

TEST(MemoryManagerTest, NewDatabaseHasNoCheckpointAndSchemaV2) {
    const auto path = tempDbPath("new");
    removeDb(path);
    {
        MemoryManager mm(path);
        EXPECT_EQ(mm.schemaVersion(), 2);
        const auto res = mm.loadCheckpoint();
        EXPECT_FALSE(res.found);
        EXPECT_FALSE(res.corrupted);
    }
    removeDb(path);
}

TEST(MemoryManagerTest, SaveLoadRoundTripPreservesV2OrganismTraitsAndContexts) {
    const auto path = tempDbPath("roundtrip");
    removeDb(path);
    {
        MemoryManager mm(path);
        OrganismState saved;
        saved.lineage_id                  = 42;
        saved.generation                  = 3;
        saved.archetype                   = BodyArchetype::Biped;
        saved.age_seconds                 = 1234.5;
        saved.total_rebirths              = 2;
        saved.physiology.energy_reserve   = 0.61f;
        saved.physiology.stamina          = 0.44f;
        saved.physiology.fatigue          = 0.32f;
        saved.physiology.arousal          = 0.77f;
        saved.physiology.allostatic_load  = 0.19f;
        saved.physiology.integrity        = 0.91f;
        saved.morphology.hypertrophy      = 0.68f;
        saved.morphology.resilience       = 0.52f;
        saved.traits.muscularity          = 0.80f;
        saved.traits.hardiness            = 0.45f;
        saved.traits.efficiency           = 0.35f;
        saved.traits.sensitivity          = 0.40f;
        saved.current_behaviour           = Behaviour::Overdrive;

        ContextMemoryTable ctx;
        ctx.at(HostContext::HighIntensity3D).baseline_ram    = 0.58f;
        ctx.at(HostContext::HighIntensity3D).expectancy_ewma = 0.65f;
        ctx.at(HostContext::HighIntensity3D).exposure_count  = 12;

        mm.saveCheckpoint(saved, SaveTrigger::BehaviourTransition, &ctx);

        const auto loaded = mm.loadCheckpoint();
        ASSERT_TRUE(loaded.found);
        EXPECT_EQ(loaded.state.lineage_id, 42u);
        EXPECT_EQ(loaded.state.generation, 3u);
        EXPECT_EQ(loaded.state.archetype, BodyArchetype::Biped);
        EXPECT_NEAR(loaded.state.age_seconds, 1234.5, 0.01);
        EXPECT_EQ(loaded.state.total_rebirths, 2u);
        EXPECT_NEAR(loaded.state.physiology.stamina, 0.44f, 0.001f);
        EXPECT_NEAR(loaded.state.physiology.fatigue, 0.32f, 0.001f);
        EXPECT_NEAR(loaded.state.morphology.hypertrophy, 0.68f, 0.001f);
        EXPECT_NEAR(loaded.state.traits.muscularity, 0.80f, 0.001f);
        EXPECT_EQ(loaded.state.current_behaviour, Behaviour::Overdrive);
        EXPECT_NEAR(loaded.contextTable.at(HostContext::HighIntensity3D).expectancy_ewma, 0.65f, 0.001f);
    }
    removeDb(path);
}

TEST(MemoryManagerTest, MigratesV1DatabaseToV2Cleanly) {
    const auto path = tempDbPath("migrate_v1");
    removeDb(path);

    // Manually construct an authentic Schema v1 SQLite database
    sqlite3* raw = nullptr;
    ASSERT_EQ(sqlite3_open(path.c_str(), &raw), SQLITE_OK);
    const char* v1Sql =
        "CREATE TABLE schema_version (version INTEGER NOT NULL);"
        "INSERT INTO schema_version (version) VALUES (1);"
        "CREATE TABLE checkpoints (id INTEGER PRIMARY KEY, timestamp INTEGER, energy REAL, health REAL, stress REAL, curiosity REAL, adaptation REAL, behaviour INTEGER, dwell_time REAL);"
        "INSERT INTO checkpoints VALUES (1, 1000, 0.42, 0.77, 0.31, 0.50, 0.10, 2, 15.0);";
    ASSERT_EQ(sqlite3_exec(raw, v1Sql, nullptr, nullptr, nullptr), SQLITE_OK);
    sqlite3_close(raw);

    {
        MemoryManager mm(path);
        EXPECT_EQ(mm.schemaVersion(), 2);
        const auto res = mm.loadCheckpoint();
        ASSERT_TRUE(res.found);
        EXPECT_NEAR(res.state.physiology.energy_reserve, 0.42f, 0.001f);
        EXPECT_NEAR(res.state.physiology.integrity, 0.77f, 0.001f);
        EXPECT_NEAR(res.state.physiology.allostatic_load, 0.31f, 0.001f);
    }
    removeDb(path);
}

TEST(MemoryManagerTest, EpisodesRingBufferIsStrictlyBoundedAt256) {
    const auto path = tempDbPath("ring256");
    removeDb(path);
    {
        MemoryManager mm(path);
        OrganismState s;
        ContextMemoryTable ctx;
        for (int i = 0; i < 300; ++i) {
            EpisodeSummary ep;
            ep.timestamp_s   = i;
            ep.context       = HostContext::HighIntensity3D;
            ep.behaviour     = Behaviour::Overdrive;
            ep.duration_s    = 20.0f;
            ep.outcome_score = 0.5f;
            mm.saveCheckpoint(s, SaveTrigger::BehaviourTransition, &ctx, &ep);
        }
        EXPECT_EQ(mm.episodeCount(), 256u);
    }
    removeDb(path);
}

TEST(EvolutionEngineTest, TraitConservationBudgetStrictlyEnforced) {
    TraitProfile t;
    t.muscularity = 0.90f;
    t.hardiness   = 0.90f;
    t.efficiency  = 0.90f;
    t.sensitivity = 0.90f;

    EvolutionEngine::normalizeTraitProfile(t);
    const float sum = t.muscularity + t.hardiness + t.efficiency + t.sensitivity;
    EXPECT_LE(sum, TraitProfile::kTraitConservationCap + 1e-4f);
}

TEST(EvolutionEngineTest, TwoStageCollapseTriggersCellularRebirthAfterFatalDwell) {
    EvolutionConfig cfg;
    cfg.fatal_collapse_dwell_seconds = 20.0f;
    EvolutionEngine evo(cfg);

    OrganismState s;
    s.generation                  = 1;
    s.age_seconds                 = 5000.0;
    s.current_behaviour           = Behaviour::Dormant;
    s.physiology.integrity        = 0.0f;
    s.physiology.energy_reserve   = 0.02f;
    s.morphology.hypertrophy      = 0.75f;
    s.traits.muscularity          = 0.80f;
    s.traits.efficiency           = 0.30f;

    ContextMemoryTable ctx;
    ctx.at(HostContext::Productivity).expectancy_ewma = -0.80f;

    std::optional<LineageArchiveRecord> archive;
    // Brief collapse does NOT kill
    EXPECT_FALSE(evo.evaluateRebirth(s, ctx, 100, 10.0f, archive));
    EXPECT_EQ(s.generation, 1u);

    // Sustained fatal dwell triggers Generation 2 Rebirth
    EXPECT_TRUE(evo.evaluateRebirth(s, ctx, 115, 15.0f, archive));
    ASSERT_TRUE(archive.has_value());
    EXPECT_EQ(archive->generation, 1u);
    EXPECT_EQ(s.generation, 2u);
    EXPECT_EQ(s.total_rebirths, 1u);
    EXPECT_NEAR(s.physiology.integrity, 1.0f, 0.001f);
    EXPECT_LT(s.morphology.hypertrophy, 0.25f);
    // Epigenetic prior retained at 50%
    EXPECT_NEAR(ctx.at(HostContext::Productivity).expectancy_ewma, -0.40f, 0.01f);
}

TEST(EcologicalLongHorizonTest, HundredHourGamingVsLaptopWorkloadsDivergeTraitsAndMorphology) {
    auto simulateHundredHours = [](bool gamingProfile) {
        EcologicalClassifier cls;
        BiologyEngine bio;
        BehaviourArbiter arbiter;
        Metabolism met;
        EvolutionEngine evo;

        OrganismState s;
        ContextMemoryTable ctx;
        ActiveEmergencies em{};

        // 100 simulated hours in 10s steps = 36,000 ticks
        constexpr int kSteps = 36000;
        constexpr float kDt  = 10.0f;

        for (int i = 0; i < kSteps; ++i) {
            HostObservation obs;
            obs.cpu_load             = {gamingProfile ? ((i % 12 < 5) ? 0.62f : 0.15f) : 0.22f, true};
            obs.ram_commit_ratio     = {gamingProfile ? 0.50f : 0.42f, true};
            obs.page_fault_rate_norm = {0.02f, true};
            obs.is_user_active       = true;

            if (gamingProfile) {
                const bool activeBurst = (i % 12 < 5);
                obs.gpu = HostObservation::GpuInfo{activeBurst ? 0.78f : 0.05f, 0.1f, 0.45f};
                obs.foreground_context = activeBurst ? HostContext::HighIntensity3D : HostContext::DesktopIdle;
                obs.input_cadence      = {activeBurst ? 0.90f : 0.15f, true};
            } else {
                obs.battery = HostObservation::BatteryInfo{0.45f, true, false, false};
                obs.foreground_context = HostContext::Productivity;
                obs.input_cadence      = {0.25f, true};
            }

            const auto eco = cls.classify(obs, ctx, kDt);
            const auto dec = arbiter.evaluate(s, eco, obs, ctx, em);
            if (dec.transition_occurred) {
                s.current_behaviour  = dec.behaviour;
                s.dwell_time_seconds = 0.0f;
            }
            s.dwell_time_seconds += kDt;

            const auto budget = met.calculate(obs, eco, s, kDt);
            s = bio.step(s, eco, budget, kDt, obs.is_user_active);
            evo.consolidateTraits(s, eco, obs, kDt);
        }
        return s;
    };

    const OrganismState gamer  = simulateHundredHours(true);
    const OrganismState laptop = simulateHundredHours(false);

    EXPECT_GT(gamer.traits.muscularity, laptop.traits.muscularity);
    EXPECT_GT(gamer.morphology.hypertrophy, laptop.morphology.hypertrophy);
    EXPECT_GT(laptop.traits.efficiency, gamer.traits.efficiency);
}
