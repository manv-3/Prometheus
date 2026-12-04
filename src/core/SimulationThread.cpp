#include "prometheus/core/SimulationThread.hpp"
#include "prometheus/core/RuntimeScheduler.hpp"
#include "prometheus/sensory/SensorWorker.hpp"
#include "prometheus/sensory/SyntheticProvider.hpp"
#include "prometheus/brain/EcologicalClassifier.hpp"
#include "prometheus/biology/BiologyEngine.hpp"
#include "prometheus/brain/BehaviourArbiter.hpp"
#include "prometheus/metabolism/Metabolism.hpp"
#include "prometheus/memory/EvolutionEngine.hpp"
#include "prometheus/memory/MemoryManager.hpp"
#include "prometheus/body/ParticleSystem.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>

namespace prometheus::core {

namespace {

struct PersistTask {
    common::OrganismState                     state{};
    memory::SaveTrigger                       trigger{memory::SaveTrigger::Periodic};
    common::ContextMemoryTable                contextTable{};
    std::optional<common::EpisodeSummary>     episode{};
    std::optional<common::LineageArchiveRecord> rebirth{};
};

class AsyncPersistenceWorker {
public:
    explicit AsyncPersistenceWorker(const std::string& dbPath)
        : memory_(dbPath)
    {}

    ~AsyncPersistenceWorker() { stopAndFlush(); }

    memory::LoadResult loadSync() {
        return memory_.loadCheckpoint();
    }

    void start() {
        if (running_.exchange(true, std::memory_order_relaxed)) return;
        worker_ = std::thread([this] { run(); });
    }

    void enqueue(PersistTask task) {
        std::lock_guard<std::mutex> lk(mtx_);
        // Bounded queue (max 8): drop redundant periodic saves if busy
        if (queue_.size() >= 8) {
            if (task.trigger == memory::SaveTrigger::Periodic) return;
            for (auto it = queue_.begin(); it != queue_.end(); ++it) {
                if (it->trigger == memory::SaveTrigger::Periodic) {
                    queue_.erase(it);
                    break;
                }
            }
            if (queue_.size() >= 8) {
                queue_.pop_front();
            }
        }
        queue_.push_back(std::move(task));
        cv_.notify_one();
    }

    void stopAndFlush() {
        if (running_.exchange(false, std::memory_order_relaxed)) {
            cv_.notify_all();
            if (worker_.joinable()) {
                worker_.join();
            }
        }
        // Drain any remaining tasks synchronously on shutdown
        std::deque<PersistTask> leftover;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            leftover.swap(queue_);
        }
        for (const auto& t : leftover) {
            execute(t);
        }
    }

private:
    void execute(const PersistTask& t) {
        memory_.saveCheckpoint(
            t.state,
            t.trigger,
            &t.contextTable,
            t.episode ? &(*t.episode) : nullptr,
            t.rebirth ? &(*t.rebirth) : nullptr);
    }

    void run() {
        while (true) {
            PersistTask task;
            {
                std::unique_lock<std::mutex> lk(mtx_);
                cv_.wait(lk, [this] {
                    return !queue_.empty() || !running_.load(std::memory_order_relaxed);
                });
                if (queue_.empty() && !running_.load(std::memory_order_relaxed)) {
                    break;
                }
                task = std::move(queue_.front());
                queue_.pop_front();
            }
            execute(task);
        }
    }

    memory::MemoryManager   memory_;
    std::mutex              mtx_;
    std::condition_variable cv_;
    std::deque<PersistTask> queue_;
    std::atomic<bool>       running_{false};
    std::thread             worker_;
};

int64_t steadyEpochSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool isSignificantEpisodeBehaviour(common::Behaviour b) noexcept {
    return b == common::Behaviour::Overdrive ||
           b == common::Behaviour::Stressed  ||
           b == common::Behaviour::Dormant   ||
           b == common::Behaviour::Exploring;
}

} // namespace

struct SimulationThread::Impl {
    std::shared_ptr<sensory::SensoryProvider> provider;
    std::unique_ptr<sensory::SensorWorker>    sensorWorker;

    brain::EcologicalClassifier   classifier;
    biology::BiologyEngine        biology;
    brain::BehaviourArbiter       arbiter;
    metabolism::Metabolism        metabolism;
    memory::EvolutionEngine       evolution;
    AsyncPersistenceWorker        persistence;
    body::ParticleSystem          particles;

    common::OrganismState         state{};
    common::ContextMemoryTable    contextTable{};
    common::EcologicalSignals     latestEcology{};
    common::MorphologyParams      latestMorphParams{};
    brain::ActiveEmergencies      activeEmergencies{};

    // Episode accumulator for episodic memory
    common::Behaviour             episodeBehaviour{common::Behaviour::Idle};
    common::HostContext           episodeContext{common::HostContext::Unknown};
    float                         episodeStartEnergy{0.85f};
    float                         episodeStartIntegrity{1.0f};
    float                         episodeDuration{0.0f};
    float                         episodeKineticSum{0.0f};
    float                         episodePeakThreat{0.0f};
    uint32_t                      episodeSamples{0};

    uint64_t                      sequence{0};
    float                         simTimeSeconds{0.0f};
    float                         overdriveHeat{0.0f};

    uint32_t                      tickCount{0};
    float                         tickAccumSeconds{0.0f};
    float                         measuredSimHz{0.0f};

    static constexpr float        kPeriodicCheckpointIntervalSeconds{60.0f};
    float                         periodicCheckpointAccumSeconds{0.0f};

    bool                          syntheticMode{false};
    std::optional<common::BodyArchetype> initialArchetype;
    std::atomic<int>              pendingArchetype{-1};
    SnapshotCallback              onSnapshot;

    std::atomic<bool>             running{false};
    std::mutex                    sleepMtx;
    std::condition_variable       sleepCv;
    std::thread                   thread;

    Impl(SnapshotCallback cb,
         std::shared_ptr<sensory::SensoryProvider> prov,
         bool synthetic,
         const std::string& dbPath,
         std::optional<common::QualityTier> fixedTier,
         std::optional<common::BodyArchetype> initArch)
        : persistence(dbPath)
        , syntheticMode(synthetic)
        , initialArchetype(initArch)
        , onSnapshot(std::move(cb))
    {
        if (prov) {
            provider = std::move(prov);
        } else {
            provider = std::make_shared<sensory::SyntheticProvider>("gaming-surge");
        }
        sensorWorker = std::make_unique<sensory::SensorWorker>(provider, 1000, 5000);
        if (fixedTier.has_value()) {
            metabolism.setFixedTier(fixedTier);
        }
    }

    void resetEpisodeAccumulator(common::Behaviour b, common::HostContext ctx) noexcept {
        episodeBehaviour      = b;
        episodeContext        = ctx;
        episodeStartEnergy    = state.physiology.energy_reserve;
        episodeStartIntegrity = state.physiology.integrity;
        episodeDuration       = 0.0f;
        episodeKineticSum     = 0.0f;
        episodePeakThreat     = 0.0f;
        episodeSamples        = 0;
    }

    void enqueueSave(memory::SaveTrigger trigger,
                     std::optional<common::EpisodeSummary> ep = std::nullopt,
                     std::optional<common::LineageArchiveRecord> rb = std::nullopt) {
        PersistTask t;
        t.state        = state;
        t.trigger      = trigger;
        t.contextTable = contextTable;
        t.episode      = ep;
        t.rebirth      = rb;
        persistence.enqueue(std::move(t));
    }

    void publishSnapshot(const common::HostObservation& obs,
                         const common::EcologicalSignals& eco,
                         const common::ComputeBudget& budget) {
        auto snap = std::make_shared<common::OrganismSnapshot>();
        snap->sequence         = ++sequence;
        snap->observation      = obs;
        snap->ecology          = eco;
        snap->state            = state;
        snap->morph_params     = latestMorphParams;
        snap->budget           = budget;
        snap->sim_time_seconds = simTimeSeconds;
        snap->measured_sim_hz  = measuredSimHz;
        snap->telemetry_source = syntheticMode ? common::TelemetrySource::Synthetic : common::TelemetrySource::Real;
        snap->dormant          = (state.current_behaviour == common::Behaviour::Dormant);
        snap->stealth          = (budget.render_mode == common::RenderMode::Stealth);

        const uint32_t cnt = std::min<uint32_t>(
            particles.activeCount(),
            common::ComputeBudget::HARD_MAX_PARTICLES);
        snap->active_particles = cnt;
        const auto* raw = particles.data();
        for (uint32_t i = 0; i < cnt; ++i) {
            snap->particles[i] = common::RenderParticle{
                raw[i].x, raw[i].y, raw[i].life, raw[i].size, raw[i].kind
            };
        }

        if (onSnapshot) {
            onSnapshot(std::shared_ptr<const common::OrganismSnapshot>(std::move(snap)));
        }
    }

    void sleepInterruptibleMs(int ms) {
        std::unique_lock<std::mutex> lk(sleepMtx);
        sleepCv.wait_for(lk, std::chrono::milliseconds(std::max(1, ms)), [this] {
            return !running.load(std::memory_order_relaxed);
        });
    }

    bool dormancyHeartbeat() {
        sensorWorker->setSampleIntervalMs(5000);
        sleepInterruptibleMs(5000);
        if (!running.load(std::memory_order_relaxed)) return false;

        const float dt = 5.0f;
        const auto obs = sensorWorker->latest();
        latestEcology = classifier.classify(obs, contextTable, dt);

        common::ComputeBudget dormantBudget = metabolism.calculate(obs, latestEcology, state, dt);
        state = biology.step(state, latestEcology, dormantBudget, dt, obs.is_user_active);
        state.dwell_time_seconds = std::min(state.dwell_time_seconds + dt, 315360000.0f);

        // Stage 2 Cellular Rebirth check after prolonged fatal zero-integrity collapse
        std::optional<common::LineageArchiveRecord> rebirthArchive;
        if (evolution.evaluateRebirth(state, contextTable, steadyEpochSeconds(), dt, rebirthArchive)) {
            latestMorphParams = biology::BiologyEngine::deriveMorphologyParams(state, latestEcology, 0.0f, dt);
            overdriveHeat = latestMorphParams.overdrive_heat;
            enqueueSave(memory::SaveTrigger::CellularRebirth, std::nullopt, rebirthArchive);
            return true; // Wake immediately as Generation N+1
        }

        const auto decision = arbiter.evaluate(state, latestEcology, obs, contextTable, activeEmergencies);
        activeEmergencies.thermal_throttling  &= !decision.cleared_emergencies.thermal_throttling;
        activeEmergencies.critical_battery    &= !decision.cleared_emergencies.critical_battery;
        activeEmergencies.biological_collapse &= !decision.cleared_emergencies.biological_collapse;
        activeEmergencies.thermal_throttling  |= decision.detected_emergencies.thermal_throttling;
        activeEmergencies.critical_battery    |= decision.detected_emergencies.critical_battery;
        activeEmergencies.biological_collapse |= decision.detected_emergencies.biological_collapse;

        latestMorphParams = biology::BiologyEngine::deriveMorphologyParams(state, latestEcology, overdriveHeat, dt);
        overdriveHeat = latestMorphParams.overdrive_heat;
        measuredSimHz = 0.2f;
        publishSnapshot(obs, latestEcology, dormantBudget);

        return decision.behaviour != common::Behaviour::Dormant;
    }

    void run() {
        RuntimeScheduler scheduler;
        scheduler.reset();

        // Load identity & memory before first tick
        {
            const auto loaded = persistence.loadSync();
            if (loaded.found) {
                state        = loaded.state;
                contextTable = loaded.contextTable;
            } else if (initialArchetype.has_value()) {
                state.archetype = *initialArchetype;
            }
        }

        persistence.start();
        sensorWorker->start();

        resetEpisodeAccumulator(state.current_behaviour, common::HostContext::Unknown);
        common::Behaviour prevBehaviour = state.current_behaviour;

        while (running.load(std::memory_order_relaxed)) {
            // Apply pending user archetype change cleanly on sim thread
            const int reqArch = pendingArchetype.exchange(-1, std::memory_order_relaxed);
            if (reqArch >= 0 && reqArch <= 2) {
                state.archetype = static_cast<common::BodyArchetype>(reqArch);
            }

            // === STAGE 1 DORMANCY LOOP (0.2 Hz heartbeat) ===
            if (state.current_behaviour == common::Behaviour::Dormant) {
                particles.trimToLimit(0);
                common::ComputeBudget frozen{};
                frozen.tier = common::QualityTier::Tier0_Dormant;
                frozen.render_mode = common::RenderMode::DormantFrozen;
                frozen.target_sim_hz = 1;
                frozen.target_render_hz = 0;
                frozen.max_particles = 0;
                latestMorphParams = biology::BiologyEngine::deriveMorphologyParams(state, latestEcology, overdriveHeat, 0.1f);
                overdriveHeat = latestMorphParams.overdrive_heat;
                publishSnapshot(sensorWorker->latest(), latestEcology, frozen);
                enqueueSave(memory::SaveTrigger::DormancyEntry);

                bool woke = false;
                while (running.load(std::memory_order_relaxed) && !woke) {
                    woke = dormancyHeartbeat();
                }
                if (!running.load(std::memory_order_relaxed)) break;

                if (state.current_behaviour == common::Behaviour::Dormant) {
                    state.current_behaviour = common::Behaviour::Recovering;
                    state.dwell_time_seconds = 0.0f;
                }
                sensorWorker->setSampleIntervalMs(1000);
                scheduler.reset();
                resetEpisodeAccumulator(state.current_behaviour, latestEcology.active_context);
                prevBehaviour = state.current_behaviour;
                enqueueSave(memory::SaveTrigger::DormancyExit);
                continue;
            }

            // === NORMAL SIMULATION TICK ===
            const float dt = scheduler.simulationTick();

            // 1. Perception
            const auto obs = sensorWorker->latest();
            latestEcology = classifier.classify(obs, contextTable, dt);
            evolution.updateContextBaseline(contextTable, obs, dt);

            // 2. Behaviour Arbiter
            const auto decision = arbiter.evaluate(
                state, latestEcology, obs, contextTable, activeEmergencies);

            std::optional<common::EpisodeSummary> completedEpisode;
            if (decision.transition_occurred) {
                if (isSignificantEpisodeBehaviour(episodeBehaviour) && episodeDuration >= 1.5f) {
                    const float avgKin = episodeSamples > 0
                        ? (episodeKineticSum / static_cast<float>(episodeSamples)) : 0.0f;
                    completedEpisode = evolution.finalizeEpisode(
                        contextTable,
                        episodeContext,
                        episodeBehaviour,
                        steadyEpochSeconds(),
                        episodeDuration,
                        avgKin,
                        episodePeakThreat,
                        state.physiology.energy_reserve - episodeStartEnergy,
                        state.physiology.integrity - episodeStartIntegrity);
                }
                state.current_behaviour  = decision.behaviour;
                state.dwell_time_seconds = 0.0f;
                resetEpisodeAccumulator(state.current_behaviour, latestEcology.active_context);
            }

            // Emergency delta update (clear-then-assert)
            activeEmergencies.thermal_throttling  &= !decision.cleared_emergencies.thermal_throttling;
            activeEmergencies.critical_battery    &= !decision.cleared_emergencies.critical_battery;
            activeEmergencies.biological_collapse &= !decision.cleared_emergencies.biological_collapse;
            activeEmergencies.thermal_throttling  |= decision.detected_emergencies.thermal_throttling;
            activeEmergencies.critical_battery    |= decision.detected_emergencies.critical_battery;
            activeEmergencies.biological_collapse |= decision.detected_emergencies.biological_collapse;

            state.dwell_time_seconds = std::min(state.dwell_time_seconds + dt, 315360000.0f);

            // 3. Budget + Biology + Trait Consolidation
            const common::ComputeBudget budget = metabolism.calculate(obs, latestEcology, state, dt);
            state = biology.step(state, latestEcology, budget, dt, obs.is_user_active);
            evolution.consolidateTraits(state, latestEcology, obs, dt);
            latestMorphParams = biology::BiologyEngine::deriveMorphologyParams(
                state, latestEcology, overdriveHeat, dt);
            overdriveHeat = latestMorphParams.overdrive_heat;

            // Adaptive sensor interval: slow down polling during Stealth
            sensorWorker->setSampleIntervalMs(
                budget.render_mode == common::RenderMode::Stealth ? 2000 : 1000);

            // Accumulate current episode telemetry
            episodeDuration   += dt;
            episodeKineticSum += latestEcology.kinetic_intensity;
            episodePeakThreat  = std::max(episodePeakThreat, latestEcology.threat_pressure);
            ++episodeSamples;

            // 4. Body Particle Kinematics
            particles.updateEcological(budget, state.current_behaviour, state.physiology.arousal, dt);

            // 5. Measured Hz
            simTimeSeconds += dt;
            ++tickCount;
            tickAccumSeconds += dt;
            if (tickAccumSeconds >= 1.0f) {
                measuredSimHz    = static_cast<float>(tickCount) / tickAccumSeconds;
                tickCount        = 0;
                tickAccumSeconds = 0.0f;
            }

            // 6. Async Persistence
            if (state.current_behaviour != prevBehaviour) {
                enqueueSave(memory::SaveTrigger::BehaviourTransition, completedEpisode);
                prevBehaviour = state.current_behaviour;
            } else {
                periodicCheckpointAccumSeconds += dt;
                if (periodicCheckpointAccumSeconds >= kPeriodicCheckpointIntervalSeconds) {
                    enqueueSave(memory::SaveTrigger::Periodic);
                    periodicCheckpointAccumSeconds = 0.0f;
                }
            }

            // 7. Publish Immutable Snapshot
            publishSnapshot(obs, latestEcology, budget);

            // 8. Sleep according to budget
            const uint32_t hz = std::clamp(
                budget.target_sim_hz,
                common::ComputeBudget::HARD_MIN_SIM_HZ,
                common::ComputeBudget::HARD_MAX_SIM_HZ);
            sleepInterruptibleMs(static_cast<int>(1000.0f / static_cast<float>(hz)));
        }

        enqueueSave(memory::SaveTrigger::CleanShutdown);
        persistence.stopAndFlush();
        sensorWorker->stop();
    }
};

SimulationThread::SimulationThread(
    SnapshotCallback onSnapshot,
    std::shared_ptr<sensory::SensoryProvider> provider,
    bool syntheticMode,
    const std::string& dbPath,
    std::optional<common::QualityTier> fixedTier,
    std::optional<common::BodyArchetype> initialArchetype)
    : impl_(std::make_unique<Impl>(
        std::move(onSnapshot),
        std::move(provider),
        syntheticMode,
        dbPath,
        fixedTier,
        initialArchetype))
{}

SimulationThread::~SimulationThread() { stop(); }

void SimulationThread::start() {
    if (impl_->running.exchange(true, std::memory_order_relaxed)) return;
    impl_->thread = std::thread([this] { impl_->run(); });
}

void SimulationThread::stop() {
    if (!impl_->running.exchange(false, std::memory_order_relaxed)) {
        if (impl_->thread.joinable()) impl_->thread.join();
        return;
    }
    impl_->sleepCv.notify_all();
    if (impl_->thread.joinable()) {
        impl_->thread.join();
    }
}

void SimulationThread::requestArchetype(common::BodyArchetype archetype) noexcept {
    impl_->pendingArchetype.store(static_cast<int>(archetype), std::memory_order_relaxed);
}

bool SimulationThread::isRunning() const noexcept {
    return impl_->running.load(std::memory_order_relaxed);
}

} // namespace prometheus::core
