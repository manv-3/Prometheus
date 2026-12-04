#pragma once

#include "prometheus/brain/BehaviourArbiter.hpp"
#include "prometheus/common/OrganismSnapshot.hpp"
#include "prometheus/core/SimulationThread.hpp"
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace prometheus::core {

/**
 * @brief Owns the organism lifecycle: starts/stops threads and publishes snapshots.
 */
class RuntimeCoordinator {
public:
    using SnapshotCallback = SimulationThread::SnapshotCallback;

    RuntimeCoordinator();
    ~RuntimeCoordinator();

    RuntimeCoordinator(const RuntimeCoordinator&) = delete;
    RuntimeCoordinator& operator=(const RuntimeCoordinator&) = delete;

    void start(bool syntheticMode = false,
               std::optional<common::QualityTier> fixedTier = std::nullopt,
               std::string syntheticCurve = "gaming-surge",
               std::optional<common::BodyArchetype> initialArchetype = std::nullopt);

    void stop();

    void setSnapshotCallback(SnapshotCallback callback);
    void requestArchetype(common::BodyArchetype archetype) noexcept;

    [[nodiscard]] std::shared_ptr<const common::OrganismSnapshot> latestSnapshot() const noexcept;
    [[nodiscard]] const brain::ActiveEmergencies& activeEmergencies() const noexcept;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace prometheus::core
