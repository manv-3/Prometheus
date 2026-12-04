#pragma once

#include "prometheus/common/EcologyMemory.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace prometheus::memory {

enum class SaveTrigger : uint8_t {
    DormancyEntry = 0,
    DormancyExit,
    BehaviourTransition,
    Periodic,
    CleanShutdown,
    CellularRebirth
};

static constexpr int32_t kSchemaVersion = 2;

struct LoadResult {
    common::OrganismState      state{};
    common::ContextMemoryTable contextTable{};
    uint32_t                   nextEpisodeSlot{0};
    bool                       found{false};
    bool                       corrupted{false};
    int32_t                    schemaVersion{0};
};

/**
 * @brief Persists organism lineage, physiology, morphology, constrained traits,
 *        context baselines, 256-entry episodic ring buffer, and lineage archive
 *        in SQLite WAL mode with automatic v1 -> v2 migration.
 */
class MemoryManager {
public:
    explicit MemoryManager(const std::string& dbPath = "prometheus.db");
    ~MemoryManager();

    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;

    [[nodiscard]] LoadResult loadCheckpoint();

    void saveCheckpoint(
        const common::OrganismState& state,
        SaveTrigger trigger,
        const common::ContextMemoryTable* contextTable = nullptr,
        const common::EpisodeSummary* completedEpisode = nullptr,
        const common::LineageArchiveRecord* rebirthRecord = nullptr);

    [[nodiscard]] uint32_t episodeCount() const noexcept;
    [[nodiscard]] uint32_t lineageArchiveCount() const noexcept;
    [[nodiscard]] int32_t  schemaVersion() const noexcept { return schemaVersion_; }

    void close();

private:
    void openDatabase();
    void createSchemaV2();
    void migrateFromV1IfNeeded();

    struct Impl;
    std::unique_ptr<Impl> impl_;
    int32_t  schemaVersion_{0};
    uint32_t nextEpisodeSlot_{0};
};

} // namespace prometheus::memory
