#include "prometheus/brain/EcologicalClassifier.hpp"
#include <algorithm>
#include <cmath>

namespace prometheus::brain {

namespace {
bool valid01(float v) noexcept {
    return std::isfinite(v);
}

float clamp01(float v) noexcept {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}
} // namespace

EcologicalClassifier::EcologicalClassifier(const EcologicalClassifierConfig& cfg) noexcept
    : cfg_(cfg)
    , threat_ema_(EmaFilter::with_time_constant(cfg.threat_tau_up, 0.0f, 1.0f))
    , kinetic_ema_(EmaFilter::with_time_constant(cfg.kinetic_tau, 0.0f, 1.0f))
    , nutrient_ema_(EmaFilter::with_time_constant(cfg.nutrient_tau, 0.0f, 1.0f))
    , fast_activity_ema_(EmaFilter::with_time_constant(cfg.novelty_fast_tau, 0.0f, 1.0f))
    , slow_activity_ema_(EmaFilter::with_time_constant(cfg.novelty_slow_tau, 0.0f, 1.0f))
    , novelty_ema_(EmaFilter::with_time_constant(2.0f, 0.0f, 1.0f))
{}

void EcologicalClassifier::reset() noexcept {
    threat_ema_.reset();
    kinetic_ema_.reset();
    nutrient_ema_.reset();
    fast_activity_ema_.reset();
    slow_activity_ema_.reset();
    novelty_ema_.reset();
    prev_context_ = common::HostContext::Unknown;
    has_prev_context_ = false;
}

common::EcologicalSignals EcologicalClassifier::classify(
    const common::HostObservation& obs,
    const common::ContextMemoryTable& baselines,
    float dt_seconds) noexcept
{
    common::EcologicalSignals out{};
    out.active_context = obs.foreground_context;
    const float safe_dt = (std::isfinite(dt_seconds) && dt_seconds > 0.0f) ? dt_seconds : 0.1f;

    const auto& ctxBase = baselines.at(obs.foreground_context);

    // -------------------------------------------------------------------------
    // 1. Threat Pressure (Contention, Thrashing, Thermal, Battery, Self-Cost)
    // -------------------------------------------------------------------------
    float threatSum = 0.0f;
    float weightSum = 0.0f;

    auto addThreat = [&](bool valid, float val, float w) noexcept {
        if (!valid || !valid01(val) || w <= 0.0f) return;
        threatSum += w * clamp01(val);
        weightSum += w;
    };

    const float faults = obs.page_fault_rate_norm.valid ? clamp01(obs.page_fault_rate_norm.value) : 0.0f;
    const bool thrashing = obs.page_fault_rate_norm.valid && faults >= 0.25f;

    // CPU contention: healthy HighIntensity3D workloads discount raw CPU load unless thrashing/hot
    if (obs.cpu_load.valid) {
        float cpuP = clamp01(obs.cpu_load.value);
        const bool thermalHealthy = !obs.thermal.has_value() || (!obs.thermal->is_throttling && obs.thermal->thermal_headroom > 0.35f);
        if (obs.foreground_context == common::HostContext::HighIntensity3D && !thrashing && thermalHealthy) {
            cpuP *= cfg_.healthy_3d_cpu_discount;
        }
        addThreat(true, cpuP, cfg_.weight_cpu_threat);
    }

    // RAM contention + context habituation (page-fault thrashing NEVER habituates)
    if (obs.ram_commit_ratio.valid) {
        const float rawRam = clamp01(obs.ram_commit_ratio.value);
        const float habOffset = thrashing ? 0.0f : std::clamp((ctxBase.baseline_ram - 0.35f) * 0.45f, 0.0f, 0.22f);
        const float habRam = clamp01(rawRam - habOffset);
        const float ramContention = obs.page_fault_rate_norm.valid
            ? clamp01(0.60f * habRam + 0.40f * faults)
            : habRam;
        addThreat(true, ramContention, cfg_.weight_ram_contention);
    }

    // Thermal pressure
    if (obs.thermal.has_value() && valid01(obs.thermal->thermal_headroom)) {
        const float thermP = obs.thermal->is_throttling ? 1.0f : clamp01(1.0f - obs.thermal->thermal_headroom);
        addThreat(true, thermP, cfg_.weight_thermal);
    }

    // GPU VRAM pressure (compute/3D saturation is kinetic unless VRAM itself is choking)
    if (obs.gpu.has_value() && valid01(obs.gpu->vram_pressure)) {
        const float vramP = clamp01(obs.gpu->vram_pressure);
        const float vramThreat = (vramP > 0.85f) ? vramP : (vramP * 0.50f);
        addThreat(true, vramThreat, cfg_.weight_gpu_vram);
    }

    out.is_fresh = (weightSum > 0.0f);
    float rawThreat = out.is_fresh ? clamp01(threatSum / weightSum) : cfg_.fallback_threat;

    // Battery critical / low boost
    if (obs.battery.has_value() && obs.battery->is_discharging) {
        if (obs.battery->is_low_battery || obs.battery->level <= 0.10f) {
            rawThreat = std::max(rawThreat, 0.85f);
        } else if (obs.battery->battery_saver || obs.battery->level <= 0.25f) {
            rawThreat = std::max(rawThreat, 0.55f);
        }
    }

    // Self-overhead safety guard
    if (obs.self_cpu_pct.valid && std::isfinite(obs.self_cpu_pct.value) &&
        obs.self_cpu_pct.value > cfg_.self_cpu_soft_cap_pct) {
        const float excess = clamp01((obs.self_cpu_pct.value - cfg_.self_cpu_soft_cap_pct) / 2.5f);
        rawThreat = std::max(rawThreat, 0.55f + 0.45f * excess);
    }
    if (obs.self_private_ws_mb.valid && std::isfinite(obs.self_private_ws_mb.value) &&
        obs.self_private_ws_mb.value > cfg_.self_memory_soft_cap_mb) {
        const float excess = clamp01((obs.self_private_ws_mb.value - cfg_.self_memory_soft_cap_mb) / 64.0f);
        rawThreat = std::max(rawThreat, 0.50f + 0.50f * excess);
    }

    // Asymmetric EMA on threat: react fast up, recover slower down
    const float currentThreat = threat_ema_.has_value() ? threat_ema_.value() : rawThreat;
    threat_ema_.set_time_constant(rawThreat >= currentThreat ? cfg_.threat_tau_up : cfg_.threat_tau_down);
    const float filteredThreat = threat_ema_.update_timed(rawThreat, safe_dt, out.is_fresh);
    out.threat_pressure = threat_ema_.has_value() ? filteredThreat : cfg_.fallback_threat;

    // -------------------------------------------------------------------------
    // 2. Kinetic Intensity (Healthy High-Flux 3D / User Engagement)
    // -------------------------------------------------------------------------
    float kinNum = 0.0f;
    float kinDen = 0.0f;

    if (obs.gpu.has_value() && valid01(obs.gpu->engine_3d_load)) {
        const float gpuFlux = std::max(clamp01(obs.gpu->engine_3d_load),
                                       0.75f * clamp01(obs.gpu->engine_compute_load));
        kinNum += 0.50f * gpuFlux;
        kinDen += 0.50f;
    }
    if (obs.input_cadence.valid) {
        kinNum += 0.25f * clamp01(obs.input_cadence.value);
        kinDen += 0.25f;
    }
    if (obs.foreground_context != common::HostContext::Unknown) {
        float ctxScore = 0.05f;
        if (obs.foreground_context == common::HostContext::HighIntensity3D) ctxScore = 0.90f;
        else if (obs.foreground_context == common::HostContext::Productivity) ctxScore = 0.25f;
        else if (obs.foreground_context == common::HostContext::MediaPlayback) ctxScore = 0.20f;
        kinNum += 0.25f * ctxScore;
        kinDen += 0.25f;
    } else if (obs.cpu_load.valid) {
        // Fallback minimal kinetic inference when foreground context unavailable
        kinNum += 0.15f * clamp01(obs.cpu_load.value * 0.5f);
        kinDen += 0.15f;
    }

    float rawKinetic = (kinDen > 0.0f) ? clamp01(kinNum / kinDen) : 0.0f;
    // Severe contention suppresses playful kinetic excitement
    if (out.threat_pressure > 0.70f) {
        rawKinetic *= clamp01(1.0f - (out.threat_pressure - 0.70f) / 0.30f);
    }
    out.kinetic_intensity = kinetic_ema_.update_timed(rawKinetic, safe_dt, true);

    // -------------------------------------------------------------------------
    // 3. Nutrient Availability (Safe Forageable Headroom)
    // -------------------------------------------------------------------------
    float powerFactor = 1.0f;
    if (obs.battery.has_value() && obs.battery->is_discharging) {
        powerFactor = obs.battery->battery_saver ? 0.35f : 0.60f;
    }
    const float cpuHeadroom = obs.cpu_load.valid ? clamp01(1.0f - obs.cpu_load.value * 0.7f) : 0.60f;
    const float ramHeadroom = obs.ram_commit_ratio.valid ? clamp01(1.0f - obs.ram_commit_ratio.value * 0.8f) : 0.60f;
    const float hostHeadroom = 0.5f * (cpuHeadroom + ramHeadroom);
    const float calmInteraction = obs.is_user_active ? 0.85f : 0.45f;
    const float rawNutrient = clamp01((1.0f - out.threat_pressure) * powerFactor *
                                      (0.65f * hostHeadroom + 0.35f * calmInteraction));
    out.nutrient_availability = nutrient_ema_.update_timed(rawNutrient, safe_dt, true);

    // -------------------------------------------------------------------------
    // 4. Novelty (Deviation from Rolling Baseline + Context Shifts)
    // -------------------------------------------------------------------------
    const float activityComposite = clamp01(
        0.40f * (obs.cpu_load.valid ? clamp01(obs.cpu_load.value) : 0.2f) +
        0.35f * out.kinetic_intensity +
        0.25f * (obs.input_cadence.valid ? clamp01(obs.input_cadence.value) : (obs.is_user_active ? 0.5f : 0.0f)));

    const float fastA = fast_activity_ema_.update_timed(activityComposite, safe_dt, true);
    const float slowA = slow_activity_ema_.update_timed(activityComposite, safe_dt, true);
    float rawNovelty = clamp01(std::abs(fastA - slowA) * 3.0f);

    if (has_prev_context_ && obs.foreground_context != prev_context_) {
        rawNovelty = std::max(rawNovelty, 0.65f);
    }
    prev_context_ = obs.foreground_context;
    has_prev_context_ = true;

    out.novelty = novelty_ema_.update_timed(rawNovelty, safe_dt, true);

    return out;
}

} // namespace prometheus::brain
