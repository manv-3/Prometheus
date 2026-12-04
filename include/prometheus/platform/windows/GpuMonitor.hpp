#pragma once

#include <memory>

namespace prometheus::platform::windows {

struct GpuReading {
    float engine3dLoad{0.0f};      // [0.0, 1.0]
    float engineComputeLoad{0.0f}; // [0.0, 1.0]
    float vramPressure{0.0f};      // [0.0, 1.0]
    bool  loadValid{false};
    bool  vramValid{false};
};

/**
 * @brief Vendor-agnostic Windows GPU monitor (PDH GPU Engine + DXGI VRAM).
 *
 * Gracefully degrades with valid=false if WDDM GPU counters or DXGI 1.4
 * adapters are unavailable.
 */
class GpuMonitor {
public:
    GpuMonitor();
    ~GpuMonitor();

    GpuMonitor(const GpuMonitor&) = delete;
    GpuMonitor& operator=(const GpuMonitor&) = delete;

    [[nodiscard]] GpuReading sample() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::platform::windows
