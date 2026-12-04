#include "prometheus/core/RuntimeCoordinator.hpp"
#include "prometheus/sensory/RealSensorProvider.hpp"
#include "prometheus/sensory/SyntheticProvider.hpp"

#include <QMetaType>
#include <mutex>

Q_DECLARE_METATYPE(std::shared_ptr<const prometheus::common::OrganismSnapshot>)

namespace prometheus::core {

struct RuntimeCoordinator::State {
    SnapshotCallback callback;
    std::unique_ptr<SimulationThread> simThread;
    brain::ActiveEmergencies activeEmergencies{};

    mutable std::mutex snapshotMtx;
    std::shared_ptr<const common::OrganismSnapshot> latest{
        std::make_shared<const common::OrganismSnapshot>()
    };
};

RuntimeCoordinator::RuntimeCoordinator()
    : state_(std::make_unique<State>())
{
    qRegisterMetaType<std::shared_ptr<const common::OrganismSnapshot>>();
}

RuntimeCoordinator::~RuntimeCoordinator() { stop(); }

void RuntimeCoordinator::setSnapshotCallback(SnapshotCallback callback) {
    state_->callback = std::move(callback);
}

void RuntimeCoordinator::start(
    bool syntheticMode,
    std::optional<common::QualityTier> fixedTier,
    std::string syntheticCurve,
    std::optional<common::BodyArchetype> initialArchetype)
{
    if (state_->simThread) return;

    std::shared_ptr<sensory::SensoryProvider> provider;
    if (syntheticMode) {
        provider = std::make_shared<sensory::SyntheticProvider>(std::move(syntheticCurve));
    } else {
        provider = std::make_shared<sensory::RealSensorProvider>();
    }

    auto wrappedCb = [st = state_.get()](std::shared_ptr<const common::OrganismSnapshot> snap) {
        {
            std::lock_guard<std::mutex> lk(st->snapshotMtx);
            st->latest = snap;
        }
        if (st->callback) {
            st->callback(std::move(snap));
        }
    };

    state_->simThread = std::make_unique<SimulationThread>(
        std::move(wrappedCb),
        std::move(provider),
        syntheticMode,
        "prometheus.db",
        fixedTier,
        initialArchetype);

    state_->simThread->start();
}

void RuntimeCoordinator::stop() {
    if (state_->simThread) {
        state_->simThread->stop();
        state_->simThread.reset();
    }
}

void RuntimeCoordinator::requestArchetype(common::BodyArchetype archetype) noexcept {
    if (state_->simThread) {
        state_->simThread->requestArchetype(archetype);
    }
}

std::shared_ptr<const common::OrganismSnapshot> RuntimeCoordinator::latestSnapshot() const noexcept {
    std::lock_guard<std::mutex> lk(state_->snapshotMtx);
    return state_->latest;
}

const brain::ActiveEmergencies& RuntimeCoordinator::activeEmergencies() const noexcept {
    return state_->activeEmergencies;
}

} // namespace prometheus::core
