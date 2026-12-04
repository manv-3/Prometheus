#include "prometheus/sensory/RealSensorProvider.hpp"

namespace prometheus::sensory {

RealSensorProvider::RealSensorProvider() = default;
RealSensorProvider::~RealSensorProvider() = default;

common::HostObservation RealSensorProvider::latest() const {
    common::HostObservation obs;
    obs.timestamp = std::chrono::steady_clock::now();

    // 1. CPU utilization (interval-based: first call returns valid=false)
    const auto cpu = cpuMonitor_.sample();
    obs.cpu_load = {cpu.load, cpu.valid};

    // 2. RAM commit & page faults
    const auto mem = memoryMonitor_.sample();
    obs.ram_commit_ratio     = {mem.commitValid ? mem.commitRatio : mem.usageFraction,
                                mem.commitValid || mem.usageValid};
    obs.page_fault_rate_norm = {mem.pageFaultRateNorm, mem.pageFaultValid};

    // 3. Self-overhead monitoring
    const auto self = selfMonitor_.sample();
    obs.self_cpu_pct       = {self.cpuPct, self.cpuValid};
    obs.self_private_ws_mb = {self.privateWsMb, self.memoryValid};

    // 4. Optional GPU telemetry (PDH 3D/Compute + DXGI VRAM)
    const auto gpu = gpuMonitor_.sample();
    if (gpu.loadValid || gpu.vramValid) {
        common::HostObservation::GpuInfo g{};
        g.engine_3d_load      = gpu.loadValid ? gpu.engine3dLoad : 0.0f;
        g.engine_compute_load = gpu.loadValid ? gpu.engineComputeLoad : 0.0f;
        g.vram_pressure       = gpu.vramValid ? gpu.vramPressure : 0.0f;
        obs.gpu = g;
    }

    // 5. Power, user input cadence, fullscreen occlusion & coarse context
    const auto ctx = contextMonitor_.sample(
        gpu.loadValid ? gpu.engine3dLoad : 0.0f,
        gpu.loadValid);
    obs.battery                 = ctx.battery;
    obs.user_idle_seconds       = {ctx.userIdleSeconds, ctx.userIdleValid};
    obs.input_cadence           = {ctx.inputCadence, ctx.inputCadenceValid};
    obs.is_user_active          = ctx.isUserActive;
    obs.is_fullscreen_exclusive = ctx.isFullscreenExclusive;
    obs.is_fullscreen_any       = ctx.isFullscreenAny;
    obs.foreground_context      = ctx.foregroundContext;

    // Thermal telemetry: unprivileged Win32 lacks universal safe readout; leave nullopt
    obs.thermal = std::nullopt;

    return obs;
}

} // namespace prometheus::sensory
