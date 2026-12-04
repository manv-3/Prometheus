#pragma once

#include <memory>

namespace prometheus::platform::windows {

/**
 * @brief Result of a host RAM & page-fault contention sample.
 */
struct MemoryReading {
    float usageFraction{0.0f};      // Physical RAM used [0.0, 1.0]
    bool  usageValid{false};
    float availableMB{0.0f};        // Available physical RAM (MB)
    bool  availableValid{false};
    float commitRatio{0.0f};        // CommitTotal / CommitLimit [0.0, 1.0]
    bool  commitValid{false};
    float pageFaultRateNorm{0.0f};  // Normalized hard page faults/sec [0.0, 1.0]
    bool  pageFaultValid{false};
};

/**
 * @brief Samples physical RAM, commit ratio, and hard page-fault rate on Windows.
 */
class MemoryMonitor {
public:
    MemoryMonitor();
    ~MemoryMonitor();

    MemoryMonitor(const MemoryMonitor&) = delete;
    MemoryMonitor& operator=(const MemoryMonitor&) = delete;

    [[nodiscard]] MemoryReading sample() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::platform::windows
