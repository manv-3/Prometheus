#pragma once

#include "prometheus/common/HostObservation.hpp"
#include <memory>
#include <optional>

namespace prometheus::platform::windows {

struct SystemContextReading {
    std::optional<common::HostObservation::BatteryInfo> battery{std::nullopt};
    float userIdleSeconds{0.0f};
    bool  userIdleValid{false};
    float inputCadence{0.0f};
    bool  inputCadenceValid{false};
    bool  isUserActive{false};
    bool  isFullscreenExclusive{false};
    bool  isFullscreenAny{false};
    common::HostContext foregroundContext{common::HostContext::Unknown};
};

/**
 * @brief Privacy-safe Windows context monitor: power/battery, input idle cadence,
 *        fullscreen occlusion, and coarse foreground category (no window titles logged).
 */
class SystemContextMonitor {
public:
    SystemContextMonitor();
    ~SystemContextMonitor();

    SystemContextMonitor(const SystemContextMonitor&) = delete;
    SystemContextMonitor& operator=(const SystemContextMonitor&) = delete;

    [[nodiscard]] SystemContextReading sample(
        float gpu3dLoad = 0.0f,
        bool gpuValid = false) const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace prometheus::platform::windows
