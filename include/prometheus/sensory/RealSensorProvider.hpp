#pragma once

#include "prometheus/sensory/SensoryProvider.hpp"
#include "prometheus/platform/windows/CpuMonitor.hpp"
#include "prometheus/platform/windows/MemoryMonitor.hpp"
#include "prometheus/platform/windows/GpuMonitor.hpp"
#include "prometheus/platform/windows/SelfMonitor.hpp"
#include "prometheus/platform/windows/SystemContextMonitor.hpp"

namespace prometheus::sensory {

/**
 * @brief Adapts all Windows ecological monitors into the portable
 *        SensoryProvider interface without leaking Win32 types.
 */
class RealSensorProvider final : public SensoryProvider {
public:
    RealSensorProvider();
    ~RealSensorProvider() override;

    [[nodiscard]] common::HostObservation latest() const override;

private:
    platform::windows::CpuMonitor           cpuMonitor_;
    platform::windows::MemoryMonitor        memoryMonitor_;
    platform::windows::GpuMonitor           gpuMonitor_;
    platform::windows::SelfMonitor          selfMonitor_;
    platform::windows::SystemContextMonitor contextMonitor_;
};

} // namespace prometheus::sensory
