#include "prometheus/sensory/SensorWorker.hpp"
#include "prometheus/sensory/SyntheticProvider.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace prometheus::sensory {

struct SensorWorker::Impl {
    std::shared_ptr<SensoryProvider> provider;
    std::atomic<int> sampleIntervalMs{1000};
    std::chrono::milliseconds staleThreshold{5000};

    std::thread thread;
    std::atomic<bool> running{false};
    std::mutex wakeMtx;
    std::condition_variable wakeCv;

    mutable std::mutex mtx;
    common::HostObservation latestObs;
    std::atomic<bool> hasObservation{false};

    void sampleOnce() {
        if (!provider) return;

        common::HostObservation obs;
        if (auto synth = std::dynamic_pointer_cast<SyntheticProvider>(provider)) {
            obs = synth->latest();
            synth->advance();
        } else {
            obs = provider->latest();
        }

        {
            std::lock_guard<std::mutex> lock(mtx);
            latestObs = obs;
        }
        hasObservation.store(true, std::memory_order_release);
    }

    void run() {
        while (running.load(std::memory_order_relaxed)) {
            sampleOnce();
            const int interval = std::clamp(sampleIntervalMs.load(std::memory_order_relaxed), 100, 15000);
            std::unique_lock<std::mutex> lk(wakeMtx);
            wakeCv.wait_for(lk, std::chrono::milliseconds(interval), [this] {
                return !running.load(std::memory_order_relaxed);
            });
        }
    }
};

SensorWorker::SensorWorker(std::shared_ptr<SensoryProvider> provider,
                           int sampleIntervalMs,
                           int staleThresholdMs)
    : impl_(std::make_unique<Impl>())
{
    impl_->provider = std::move(provider);
    impl_->sampleIntervalMs.store(std::clamp(sampleIntervalMs, 100, 15000), std::memory_order_relaxed);
    if (staleThresholdMs > 0) {
        impl_->staleThreshold = std::chrono::milliseconds(staleThresholdMs);
    }
}

SensorWorker::~SensorWorker() { stop(); }

void SensorWorker::start() {
    if (impl_->running.load(std::memory_order_relaxed)) return;
    impl_->sampleOnce();
    impl_->running.store(true, std::memory_order_relaxed);
    impl_->thread = std::thread([this] { impl_->run(); });
}

void SensorWorker::stop() {
    if (!impl_->running.exchange(false, std::memory_order_relaxed)) {
        if (impl_->thread.joinable()) impl_->thread.join();
        return;
    }
    impl_->wakeCv.notify_all();
    if (impl_->thread.joinable()) {
        impl_->thread.join();
    }
}

void SensorWorker::setSampleIntervalMs(int intervalMs) noexcept {
    const int clamped = std::clamp(intervalMs, 100, 15000);
    impl_->sampleIntervalMs.store(clamped, std::memory_order_relaxed);
    impl_->staleThreshold = std::chrono::milliseconds(std::max(5000, clamped * 3));
}

common::HostObservation SensorWorker::latest() const {
    std::lock_guard<std::mutex> lock(impl_->mtx);
    common::HostObservation obs = impl_->latestObs;

    if (!impl_->hasObservation.load(std::memory_order_acquire)) {
        return obs;
    }

    const auto age = std::chrono::steady_clock::now() - obs.timestamp;
    if (age > impl_->staleThreshold) {
        obs.cpu_load.valid             = false;
        obs.ram_commit_ratio.valid     = false;
        obs.page_fault_rate_norm.valid = false;
        obs.self_cpu_pct.valid         = false;
        obs.self_private_ws_mb.valid   = false;
        obs.user_idle_seconds.valid    = false;
        obs.input_cadence.valid        = false;
        obs.gpu                        = std::nullopt;
    }
    return obs;
}

} // namespace prometheus::sensory
