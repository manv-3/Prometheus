#pragma once

#include "prometheus/sensory/SensoryProvider.hpp"
#include <memory>

namespace prometheus::sensory {

/**
 * @brief Background thread that samples a SensoryProvider at an adaptive
 *        interval and maintains a mutex-protected latest HostObservation.
 *
 * Staleness detection ensures observations older than staleThresholdMs have
 * their validity flags cleared (missing data is never zero).
 */
class SensorWorker {
public:
    explicit SensorWorker(std::shared_ptr<SensoryProvider> provider,
                          int sampleIntervalMs = 1000,
                          int staleThresholdMs = 5000);
    ~SensorWorker();

    SensorWorker(const SensorWorker&) = delete;
    SensorWorker& operator=(const SensorWorker&) = delete;

    void start();
    void stop();

    /// Dynamically adjust polling interval (e.g. 500ms active, 5000ms dormant).
    void setSampleIntervalMs(int intervalMs) noexcept;

    [[nodiscard]] common::HostObservation latest() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::sensory
