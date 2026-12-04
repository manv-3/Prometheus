#pragma once

#include "prometheus/brain/BehaviourArbiter.hpp"
#include "prometheus/common/OrganismSnapshot.hpp"
#include "prometheus/sensory/SensoryProvider.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace prometheus::core {

/**
 * @brief Runs the 7-engine ecological organism loop on a dedicated thread
 *        and offloads SQLite Schema v2 writes to a bounded persistence worker.
 */
class SimulationThread {
public:
    using SnapshotCallback = std::function<void(std::shared_ptr<const common::OrganismSnapshot>)>;

    explicit SimulationThread(
        SnapshotCallback onSnapshot = nullptr,
        std::shared_ptr<sensory::SensoryProvider> provider = nullptr,
        bool syntheticMode = false,
        const std::string& dbPath = "prometheus.db",
        std::optional<common::QualityTier> fixedTier = std::nullopt,
        std::optional<common::BodyArchetype> initialArchetype = std::nullopt);
    ~SimulationThread();

    SimulationThread(const SimulationThread&) = delete;
    SimulationThread& operator=(const SimulationThread&) = delete;

    void start();
    void stop();

    void requestArchetype(common::BodyArchetype archetype) noexcept;
    [[nodiscard]] bool isRunning() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::core
