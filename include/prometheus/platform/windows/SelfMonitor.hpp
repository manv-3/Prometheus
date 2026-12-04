#pragma once

#include <memory>

namespace prometheus::platform::windows {

struct SelfReading {
    float cpuPct{0.0f};         // Normalized [0, 100]
    bool  cpuValid{false};
    float privateWsMb{0.0f};    // Process private bytes / working set in MB
    bool  memoryValid{false};
};

/**
 * @brief Measures PROMETHEUS's own CPU and memory footprint for self-throttling.
 */
class SelfMonitor {
public:
    SelfMonitor();
    ~SelfMonitor();

    SelfMonitor(const SelfMonitor&) = delete;
    SelfMonitor& operator=(const SelfMonitor&) = delete;

    [[nodiscard]] SelfReading sample() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::platform::windows
