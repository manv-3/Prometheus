#include "prometheus/metabolism/Metabolism.hpp"
#include <algorithm>
#include <cmath>

namespace prometheus::metabolism {

Metabolism::Metabolism(const TierBudget& tiers, const MetabolismConfig& config) noexcept
    : tiers_(tiers)
    , config_(config)
{}

common::QualityTier Metabolism::behaviourToTier(common::Behaviour behaviour) noexcept {
    switch (behaviour) {
        case common::Behaviour::Dormant:    return common::QualityTier::Tier0_Dormant;
        case common::Behaviour::Stressed:   return common::QualityTier::Tier1_Critical;
        case common::Behaviour::Recovering: return common::QualityTier::Tier2_Constrained;
        case common::Behaviour::Foraging:   return common::QualityTier::Tier3_Nominal;
        case common::Behaviour::Idle:       return common::QualityTier::Tier3_Nominal;
        case common::Behaviour::Observing:  return common::QualityTier::Tier3_Nominal;
        case common::Behaviour::Exploring:  return common::QualityTier::Tier4_Optimal;
        case common::Behaviour::Overdrive:  return common::QualityTier::Tier4_Optimal;
        default:                            return common::QualityTier::Tier3_Nominal;
    }
}

common::QualityTier Metabolism::threatCapTier(float threatPressure) const noexcept {
    if (!std::isfinite(threatPressure)) return common::QualityTier::Tier2_Constrained;
    if (threatPressure >= config_.threatCapTier1) return common::QualityTier::Tier0_Dormant;
    if (threatPressure >= config_.threatCapTier2) return common::QualityTier::Tier1_Critical;
    if (threatPressure >= config_.threatCapTier3) return common::QualityTier::Tier2_Constrained;
    if (threatPressure >= config_.threatCapTier4) return common::QualityTier::Tier3_Nominal;
    return common::QualityTier::Tier4_Optimal;
}

common::QualityTier Metabolism::integrityCapTier(float integrity) noexcept {
    if (!std::isfinite(integrity)) return common::QualityTier::Tier1_Critical;
    if (integrity < 0.30f) return common::QualityTier::Tier1_Critical;
    if (integrity < 0.55f) return common::QualityTier::Tier2_Constrained;
    return common::QualityTier::Tier4_Optimal;
}

common::QualityTier Metabolism::selfOverheadCapTier(const common::HostObservation& host) const noexcept {
    common::QualityTier cap = common::QualityTier::Tier4_Optimal;
    if (host.self_cpu_pct.valid && std::isfinite(host.self_cpu_pct.value)) {
        if (host.self_cpu_pct.value > config_.selfCpuSoftCapPct * 1.6f) {
            cap = std::min(cap, common::QualityTier::Tier1_Critical);
        } else if (host.self_cpu_pct.value > config_.selfCpuSoftCapPct) {
            cap = std::min(cap, common::QualityTier::Tier2_Constrained);
        }
    }
    if (host.self_private_ws_mb.valid && std::isfinite(host.self_private_ws_mb.value)) {
        if (host.self_private_ws_mb.value > config_.selfMemorySoftCapMb * 1.5f) {
            cap = std::min(cap, common::QualityTier::Tier1_Critical);
        } else if (host.self_private_ws_mb.value > config_.selfMemorySoftCapMb) {
            cap = std::min(cap, common::QualityTier::Tier2_Constrained);
        }
    }
    return cap;
}

const common::ComputeBudget& Metabolism::tierToBudget(common::QualityTier tier) const noexcept {
    switch (tier) {
        case common::QualityTier::Tier0_Dormant:     return tiers_.dormant;
        case common::QualityTier::Tier1_Critical:    return tiers_.survival;
        case common::QualityTier::Tier2_Constrained: return tiers_.reduced;
        case common::QualityTier::Tier3_Nominal:     return tiers_.nominal;
        case common::QualityTier::Tier4_Optimal:     return tiers_.optimal;
        default:                                     return tiers_.nominal;
    }
}

common::ComputeBudget Metabolism::clampToHardLimits(const common::ComputeBudget& proposed) noexcept {
    common::ComputeBudget safe = proposed;
    safe.max_particles    = std::min(safe.max_particles, common::ComputeBudget::HARD_MAX_PARTICLES);
    safe.target_sim_hz    = std::clamp(safe.target_sim_hz,
                                       common::ComputeBudget::HARD_MIN_SIM_HZ,
                                       common::ComputeBudget::HARD_MAX_SIM_HZ);
    safe.target_render_hz = std::clamp(safe.target_render_hz,
                                       common::ComputeBudget::HARD_MIN_RENDER_HZ,
                                       common::ComputeBudget::HARD_MAX_RENDER_HZ);
    safe.rig_tessellation_lod = std::min<uint8_t>(safe.rig_tessellation_lod, 2);
    return safe;
}

void Metabolism::setFixedTier(std::optional<common::QualityTier> tier) noexcept {
    fixedTier_ = tier;
    if (tier.has_value()) {
        currentTier_   = *tier;
        secondsInTier_ = 0.0f;
    }
}

common::ComputeBudget Metabolism::calculate(
    const common::HostObservation& host,
    const common::EcologicalSignals& ecology,
    const common::OrganismState& organism,
    float dt) noexcept
{
    if (dt > 0.0f && std::isfinite(dt)) {
        secondsInTier_ += dt;
    }

    // Fixed-complexity baseline mode for benchmark comparisons
    if (fixedTier_.has_value()) {
        currentTier_ = *fixedTier_;
        return clampToHardLimits(tierToBudget(currentTier_));
    }

    // 1. Target tier constrained by behaviour, threat, integrity, and self-overhead
    common::QualityTier targetTier = behaviourToTier(organism.current_behaviour);
    targetTier = std::min(targetTier, threatCapTier(ecology.threat_pressure));
    targetTier = std::min(targetTier, integrityCapTier(organism.physiology.integrity));
    targetTier = std::min(targetTier, selfOverheadCapTier(host));

    // 2. Asymmetric pacing: degrade immediately, recover one tier per dwell interval
    if (targetTier <= currentTier_) {
        if (targetTier < currentTier_) {
            secondsInTier_ = 0.0f;
        }
        currentTier_ = targetTier;
    } else if (secondsInTier_ >= config_.tierRestoreIntervalSeconds) {
        currentTier_ = static_cast<common::QualityTier>(static_cast<uint8_t>(currentTier_) + 1);
        secondsInTier_ = 0.0f;
    }

    common::ComputeBudget budget = tierToBudget(currentTier_);

    // 3. Adaptive Fullscreen Stealth & GPU Contention Guard
    if (organism.current_behaviour == common::Behaviour::Dormant ||
        currentTier_ == common::QualityTier::Tier0_Dormant) {
        budget.render_mode          = common::RenderMode::DormantFrozen;
        budget.target_render_hz     = 0;
        budget.max_particles        = 0;
        budget.rig_tessellation_lod = 0;
        budget.enable_vascular_glow = false;
        budget.enable_locomotion    = false;
        return clampToHardLimits(budget);
    }

    const bool gpuSaturated = host.gpu.has_value() &&
        ((std::isfinite(host.gpu->engine_3d_load) && host.gpu->engine_3d_load >= config_.stealthGpuSaturationThreshold) ||
         (std::isfinite(host.gpu->vram_pressure) && host.gpu->vram_pressure >= config_.stealthGpuSaturationThreshold));

    const bool triggerStealth =
        host.is_fullscreen_exclusive ||
        (host.is_fullscreen_any && (gpuSaturated || !config_.allowCornerBadgeInLightFullscreen));

    if (triggerStealth) {
        // Yield 100% GPU rendering while letting C++ biology run lean at 2-5 Hz
        budget.render_mode          = common::RenderMode::Stealth;
        budget.target_render_hz     = 0;
        budget.target_sim_hz        = std::min(budget.target_sim_hz, 5u);
        budget.max_particles        = 0;
        budget.rig_tessellation_lod = 0;
        budget.enable_vascular_glow = false;
        budget.enable_complex_physics = false;
        budget.enable_locomotion    = false;
    } else if (host.is_fullscreen_any && config_.allowCornerBadgeInLightFullscreen) {
        budget.render_mode          = common::RenderMode::CornerBadge;
        budget.target_render_hz     = std::min(budget.target_render_hz, 5u);
        budget.target_sim_hz        = std::min(budget.target_sim_hz, 10u);
        budget.max_particles        = 0;
        budget.rig_tessellation_lod = 0;
        budget.enable_vascular_glow = false;
        budget.enable_locomotion    = false;
    } else if (gpuSaturated) {
        // Windowed GPU saturation: drop visual embellishments sharply
        budget.render_mode          = common::RenderMode::Reduced;
        budget.target_render_hz     = std::min(budget.target_render_hz, 12u);
        budget.max_particles        = std::min(budget.max_particles, 40u);
        budget.rig_tessellation_lod = 1;
        budget.enable_vascular_glow = false;
    }

    return clampToHardLimits(budget);
}

TierBudget Metabolism::defaultTiers() noexcept {
    TierBudget t;

    t.dormant.tier                   = common::QualityTier::Tier0_Dormant;
    t.dormant.render_mode            = common::RenderMode::DormantFrozen;
    t.dormant.max_particles          = 0;
    t.dormant.target_sim_hz          = 1;
    t.dormant.target_render_hz       = 0;
    t.dormant.rig_tessellation_lod   = 0;
    t.dormant.enable_complex_physics = false;
    t.dormant.enable_vascular_glow   = false;
    t.dormant.enable_locomotion      = false;

    t.survival.tier                   = common::QualityTier::Tier1_Critical;
    t.survival.render_mode            = common::RenderMode::Reduced;
    t.survival.max_particles          = 15;
    t.survival.target_sim_hz          = 5;
    t.survival.target_render_hz       = 5;
    t.survival.rig_tessellation_lod   = 0;
    t.survival.enable_complex_physics = false;
    t.survival.enable_vascular_glow   = false;
    t.survival.enable_locomotion      = false;

    t.reduced.tier                   = common::QualityTier::Tier2_Constrained;
    t.reduced.render_mode            = common::RenderMode::Reduced;
    t.reduced.max_particles          = 50;
    t.reduced.target_sim_hz          = 12;
    t.reduced.target_render_hz       = 12;
    t.reduced.rig_tessellation_lod   = 1;
    t.reduced.enable_complex_physics = false;
    t.reduced.enable_vascular_glow   = false;
    t.reduced.enable_locomotion      = true;

    t.nominal.tier                   = common::QualityTier::Tier3_Nominal;
    t.nominal.render_mode            = common::RenderMode::Full;
    t.nominal.max_particles          = 140;
    t.nominal.target_sim_hz          = 20;
    t.nominal.target_render_hz       = 20;
    t.nominal.rig_tessellation_lod   = 2;
    t.nominal.enable_complex_physics = true;
    t.nominal.enable_vascular_glow   = true;
    t.nominal.enable_locomotion      = true;

    t.optimal.tier                   = common::QualityTier::Tier4_Optimal;
    t.optimal.render_mode            = common::RenderMode::Full;
    t.optimal.max_particles          = 280;
    t.optimal.target_sim_hz          = 30;
    t.optimal.target_render_hz       = 30;
    t.optimal.rig_tessellation_lod   = 2;
    t.optimal.enable_complex_physics = true;
    t.optimal.enable_vascular_glow   = true;
    t.optimal.enable_locomotion      = true;

    return t;
}

} // namespace prometheus::metabolism
