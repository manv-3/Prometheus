#include "prometheus/biology/BiologyEngine.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace prometheus::biology {

namespace {
bool finite(float v) noexcept { return std::isfinite(v); }
float clamp01(float v) noexcept { return finite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }

float computeBudgetCostFactor(const common::ComputeBudget& b) noexcept {
    const float hzNorm = std::clamp(static_cast<float>(b.target_sim_hz) / 30.0f, 0.05f, 1.5f);
    const float partNorm = std::clamp(
        static_cast<float>(b.max_particles) / 300.0f, 0.0f, 1.5f);
    const float shaderCost = b.enable_vascular_glow ? 0.15f : 0.0f;
    return std::clamp(0.10f + 0.50f * hzNorm + 0.25f * partNorm + shaderCost, 0.05f, 1.5f);
}
} // namespace

bool BiologyEngine::validate_config(const BiologyConfig& cfg) noexcept {
    const float* nonNeg[] = {
        &cfg.basal_energy_burn_rate, &cfg.tier_energy_burn_factor,
        &cfg.threat_energy_burn_factor, &cfg.base_trophic_gain_rate,
        &cfg.overdrive_stamina_drain_rate, &cfg.exploring_stamina_drain_rate,
        &cfg.stamina_refill_rate, &cfg.overdrive_fatigue_rate,
        &cfg.fatigue_recovery_rate, &cfg.arousal_rise_rate,
        &cfg.arousal_decay_rate, &cfg.load_rise_rate, &cfg.load_decay_rate,
        &cfg.starvation_load_weight, &cfg.load_damage_rate,
        &cfg.starve_damage_rate, &cfg.heal_rate,
        &cfg.hypertrophy_growth_rate, &cfg.hypertrophy_atrophy_rate,
        &cfg.resilience_hormesis_rate, &cfg.resilience_erosion_rate
    };
    for (const float* p : nonNeg) {
        if (!finite(*p) || *p < 0.0f) return false;
    }

    if (!finite(cfg.low_energy_threshold) || cfg.low_energy_threshold <= 0.01f || cfg.low_energy_threshold >= 0.99f) return false;
    if (!finite(cfg.critical_energy_threshold) || cfg.critical_energy_threshold <= 0.01f || cfg.critical_energy_threshold >= cfg.low_energy_threshold) return false;
    if (!finite(cfg.critical_load_threshold) || cfg.critical_load_threshold <= 0.05f || cfg.critical_load_threshold >= 0.99f) return false;
    if (!finite(cfg.heal_energy_threshold) || cfg.heal_energy_threshold <= cfg.critical_energy_threshold || cfg.heal_energy_threshold >= 0.99f) return false;
    if (!finite(cfg.heal_load_threshold) || cfg.heal_load_threshold <= 0.01f || cfg.heal_load_threshold >= cfg.critical_load_threshold) return false;

    if (!finite(cfg.max_substep_seconds) || cfg.max_substep_seconds <= 0.001f) return false;
    if (!finite(cfg.max_total_dt_seconds) || cfg.max_total_dt_seconds < cfg.max_substep_seconds) return false;
    if (cfg.max_total_dt_seconds > 200.0f * cfg.max_substep_seconds) return false;

    return true;
}

BiologyEngine::BiologyEngine(const BiologyConfig& cfg) noexcept
    : cfg_(validate_config(cfg) ? cfg : BiologyConfig{}) {}

bool BiologyEngine::set_config(const BiologyConfig& cfg) noexcept {
    if (!validate_config(cfg)) return false;
    cfg_ = cfg;
    return true;
}

common::OrganismState BiologyEngine::sanitizeState(const common::OrganismState& s) const noexcept {
    common::OrganismState out = s;
    out.physiology.energy_reserve  = finite(s.physiology.energy_reserve) ? clamp01(s.physiology.energy_reserve) : 0.0f;
    out.physiology.stamina         = finite(s.physiology.stamina) ? clamp01(s.physiology.stamina) : 0.0f;
    out.physiology.fatigue         = finite(s.physiology.fatigue) ? clamp01(s.physiology.fatigue) : 0.5f;
    out.physiology.arousal         = finite(s.physiology.arousal) ? clamp01(s.physiology.arousal) : 0.2f;
    out.physiology.allostatic_load = finite(s.physiology.allostatic_load) ? clamp01(s.physiology.allostatic_load) : 0.5f;
    out.physiology.integrity       = finite(s.physiology.integrity) ? clamp01(s.physiology.integrity) : 0.0f;

    out.morphology.hypertrophy = finite(s.morphology.hypertrophy) ? clamp01(s.morphology.hypertrophy) : 0.2f;
    out.morphology.resilience  = finite(s.morphology.resilience) ? clamp01(s.morphology.resilience) : 0.1f;

    auto clampTrait = [](float t) noexcept {
        return finite(t)
            ? std::clamp(t, common::TraitProfile::kTraitMin, common::TraitProfile::kTraitMax)
            : 0.5f;
    };
    out.traits.muscularity = clampTrait(s.traits.muscularity);
    out.traits.hardiness   = clampTrait(s.traits.hardiness);
    out.traits.efficiency  = clampTrait(s.traits.efficiency);
    out.traits.sensitivity = clampTrait(s.traits.sensitivity);

    if (!std::isfinite(out.age_seconds) || out.age_seconds < 0.0) out.age_seconds = 0.0;
    if (!finite(out.dwell_time_seconds) || out.dwell_time_seconds < 0.0f) out.dwell_time_seconds = 0.0f;
    if (!finite(out.fatal_collapse_dwell_seconds) || out.fatal_collapse_dwell_seconds < 0.0f) {
        out.fatal_collapse_dwell_seconds = 0.0f;
    }
    if (static_cast<uint8_t>(out.current_behaviour) > static_cast<uint8_t>(common::Behaviour::Overdrive)) {
        out.current_behaviour = common::Behaviour::Idle;
    }
    if (static_cast<uint8_t>(out.archetype) > static_cast<uint8_t>(common::BodyArchetype::SymbiontCore)) {
        out.archetype = common::BodyArchetype::Quadruped;
    }
    return out;
}

common::OrganismState BiologyEngine::singleSubstep(
    const common::OrganismState& s,
    const common::EcologicalSignals& eco,
    float computeCost,
    float dt,
    bool is_user_active) const noexcept
{
    common::OrganismState next = s;
    const auto& p = s.physiology;
    const auto& m = s.morphology;
    const auto& t = s.traits;

    const float threat   = clamp01(eco.threat_pressure);
    const float kinetic  = clamp01(eco.kinetic_intensity);
    const float nutrient = clamp01(eco.nutrient_availability);
    const float novelty  = clamp01(eco.novelty);

    // -------------------------------------------------------------------------
    // 1. Arousal & Allostatic Load (Affect Circumplex split)
    // -------------------------------------------------------------------------
    const float aTarget = clamp01(
        0.75f * kinetic +
        0.32f * threat +
        0.25f * novelty +
        (is_user_active ? 0.08f : 0.0f) -
        0.28f * p.fatigue);
    const float kArousal = (aTarget >= p.arousal) ? cfg_.arousal_rise_rate : cfg_.arousal_decay_rate;
    next.physiology.arousal = clamp01(aTarget + (p.arousal - aTarget) * std::exp(-kArousal * dt));

    const float starveDrive = clamp01(
        (cfg_.low_energy_threshold - p.energy_reserve) / cfg_.low_energy_threshold);
    const bool isActiveExertion = (s.current_behaviour == common::Behaviour::Overdrive ||
                                   s.current_behaviour == common::Behaviour::Exploring);
    const float overworkDrive = (isActiveExertion && p.fatigue > 0.75f)
        ? clamp01((p.fatigue - 0.75f) / 0.25f) : 0.0f;

    const float sensAmp = 1.0f + 0.25f * (t.sensitivity - 0.5f);
    const float hardMitigation = 1.0f - std::clamp(0.30f * m.resilience + 0.30f * (t.hardiness - 0.1f), 0.0f, 0.55f);
    const float lTarget = clamp01(
        (threat * sensAmp + cfg_.starvation_load_weight * starveDrive + 0.30f * overworkDrive) *
        hardMitigation);
    const float kLoad = (lTarget >= p.allostatic_load) ? cfg_.load_rise_rate : cfg_.load_decay_rate;
    next.physiology.allostatic_load = clamp01(
        lTarget + (p.allostatic_load - lTarget) * std::exp(-kLoad * dt));

    // -------------------------------------------------------------------------
    // 2. Energy Reserve & Trophic Foraging
    // -------------------------------------------------------------------------
    float actBurnFactor = 1.0f;
    float gainFactor    = 0.5f;
    switch (s.current_behaviour) {
        case common::Behaviour::Dormant:    actBurnFactor = 0.12f; gainFactor = 0.35f; break;
        case common::Behaviour::Recovering: actBurnFactor = 0.35f; gainFactor = 1.25f; break;
        case common::Behaviour::Foraging:   actBurnFactor = 0.60f; gainFactor = 1.65f; break;
        case common::Behaviour::Idle:       actBurnFactor = 0.65f; gainFactor = 0.70f; break;
        case common::Behaviour::Observing:  actBurnFactor = 0.85f; gainFactor = 0.55f; break;
        case common::Behaviour::Exploring:  actBurnFactor = 2.00f; gainFactor = 0.15f; break;
        case common::Behaviour::Stressed:   actBurnFactor = 2.60f; gainFactor = 0.00f; break;
        case common::Behaviour::Overdrive:  actBurnFactor = 3.20f; gainFactor = 0.00f; break;
        default: break;
    }

    const float traitBurnMod = std::clamp(
        1.0f + 0.35f * (t.muscularity - 0.5f) - 0.40f * (t.efficiency - 0.5f),
        0.45f, 1.50f);
    const float basalAndActBurn =
        cfg_.basal_energy_burn_rate * actBurnFactor * traitBurnMod +
        cfg_.tier_energy_burn_factor * computeCost +
        cfg_.threat_energy_burn_factor * threat;

    const float sensGainMod = 1.0f + 0.30f * (t.sensitivity - 0.5f);
    const float trophicGain = cfg_.base_trophic_gain_rate * gainFactor * nutrient * sensGainMod;

    // -------------------------------------------------------------------------
    // 3. Stamina & Fatigue (Burst Buffer vs. Metabolic Debt)
    // -------------------------------------------------------------------------
    float fatigueDelta = 0.0f;
    float staminaDrain = 0.0f;
    float staminaRefill = 0.0f;

    const float muscleEfficiency = 1.0f + 0.35f * m.hypertrophy + 0.25f * (t.muscularity - 0.5f);

    if (s.current_behaviour == common::Behaviour::Overdrive) {
        staminaDrain = (cfg_.overdrive_stamina_drain_rate * (0.6f + 0.4f * next.physiology.arousal)) /
                       std::max(0.5f, muscleEfficiency);
        fatigueDelta = cfg_.overdrive_fatigue_rate * (0.7f + 0.3f * next.physiology.arousal);
    } else if (s.current_behaviour == common::Behaviour::Exploring) {
        staminaDrain = cfg_.exploring_stamina_drain_rate / std::max(0.5f, muscleEfficiency);
        fatigueDelta = 0.004f;
    } else if (s.current_behaviour == common::Behaviour::Stressed) {
        staminaDrain = 0.020f;
        fatigueDelta = 0.015f;
    } else if (s.current_behaviour == common::Behaviour::Recovering) {
        fatigueDelta = -cfg_.fatigue_recovery_rate * (0.45f + 0.55f * nutrient);
        if (p.energy_reserve > 0.10f) {
            staminaRefill = cfg_.stamina_refill_rate * 1.9f;
        }
    } else if (s.current_behaviour == common::Behaviour::Dormant) {
        fatigueDelta = -cfg_.fatigue_recovery_rate * 0.60f;
        if (p.energy_reserve > 0.10f) {
            staminaRefill = cfg_.stamina_refill_rate * 0.80f;
        }
    } else {
        // Idle / Foraging / Observing: mild stamina refill, tiny fatigue bleed when calm
        if (p.energy_reserve > 0.15f) {
            staminaRefill = cfg_.stamina_refill_rate * 0.75f;
        }
        if (next.physiology.arousal < 0.30f && next.physiology.allostatic_load < 0.30f) {
            fatigueDelta = -0.008f;
        }
    }

    next.physiology.fatigue = clamp01(p.fatigue + fatigueDelta * dt);
    const float staminaMax = std::clamp(1.0f - 0.65f * next.physiology.fatigue, 0.15f, 1.0f);
    next.physiology.stamina = std::clamp(
        p.stamina + (staminaRefill - staminaDrain) * dt,
        0.0f,
        staminaMax);

    // -------------------------------------------------------------------------
    // 4. Integrity (Structural Health)
    // -------------------------------------------------------------------------
    const float loadDamageDrive = clamp01(
        (next.physiology.allostatic_load - cfg_.critical_load_threshold) /
        (1.0f - cfg_.critical_load_threshold));
    const float starveDamageDrive = clamp01(
        (cfg_.critical_energy_threshold - p.energy_reserve) / cfg_.critical_energy_threshold);

    const float damageRate = (cfg_.load_damage_rate * loadDamageDrive * (1.0f - 0.25f * (t.hardiness - 0.1f))) +
                             (cfg_.starve_damage_rate * starveDamageDrive);

    float healRate = 0.0f;
    if (next.physiology.allostatic_load < cfg_.heal_load_threshold &&
        p.energy_reserve > cfg_.heal_energy_threshold &&
        p.integrity < 1.0f) {
        const float eFactor = (p.energy_reserve - cfg_.heal_energy_threshold) / (1.0f - cfg_.heal_energy_threshold);
        const float lFactor = (cfg_.heal_load_threshold - next.physiology.allostatic_load) / cfg_.heal_load_threshold;
        const float restBoost = (s.current_behaviour == common::Behaviour::Recovering) ? 2.2f : 1.0f;
        healRate = cfg_.heal_rate * eFactor * lFactor * restBoost;
    }

    const float healEnergyCost = healRate * 0.40f;
    next.physiology.energy_reserve = clamp01(p.energy_reserve + (trophicGain - basalAndActBurn - healEnergyCost) * dt);
    next.physiology.integrity      = clamp01(p.integrity + (healRate - damageRate) * dt);

    // -------------------------------------------------------------------------
    // 5. Slow Morphology (Hypertrophy & Resilience Hormesis)
    // -------------------------------------------------------------------------
    const float hypertrophyCeiling = std::clamp(0.55f + 0.45f * t.muscularity, 0.40f, 1.0f);
    if ((s.current_behaviour == common::Behaviour::Overdrive ||
         s.current_behaviour == common::Behaviour::Exploring) &&
        next.physiology.arousal > 0.52f &&
        next.physiology.energy_reserve > 0.40f &&
        next.physiology.integrity > 0.55f &&
        next.physiology.allostatic_load < 0.65f) {
        const float anabolicDrive = (s.current_behaviour == common::Behaviour::Overdrive) ? 1.0f : 0.35f;
        const float headRoom = std::max(0.0f, hypertrophyCeiling - m.hypertrophy);
        next.morphology.hypertrophy = clamp01(
            m.hypertrophy + cfg_.hypertrophy_growth_rate * anabolicDrive * headRoom * dt);
    } else if (s.current_behaviour == common::Behaviour::Dormant ||
               next.physiology.energy_reserve < 0.18f) {
        const float floorVal = 0.10f;
        if (m.hypertrophy > floorVal) {
            next.morphology.hypertrophy = std::max(floorVal, m.hypertrophy - cfg_.hypertrophy_atrophy_rate * dt);
        }
    }

    if (s.current_behaviour == common::Behaviour::Recovering &&
        next.physiology.integrity > 0.60f &&
        next.physiology.allostatic_load >= 0.18f &&
        next.physiology.allostatic_load <= 0.55f) {
        next.morphology.resilience = clamp01(
            m.resilience + cfg_.resilience_hormesis_rate * (1.0f - m.resilience) * dt);
    } else if (next.physiology.integrity < 0.25f) {
        next.morphology.resilience = clamp01(m.resilience - cfg_.resilience_erosion_rate * dt);
    }

    return next;
}

common::OrganismState BiologyEngine::step(
    const common::OrganismState& prev,
    const common::EcologicalSignals& eco,
    const common::ComputeBudget& active_budget,
    float dt_seconds,
    bool is_user_active) const noexcept
{
    if (!finite(dt_seconds) || dt_seconds <= 0.0f) {
        return prev;
    }

    const float cappedDt = std::min(dt_seconds, cfg_.max_total_dt_seconds);
    common::OrganismState iter = sanitizeState(prev);
    iter.age_seconds += static_cast<double>(cappedDt);

    const float computeCost = computeBudgetCostFactor(active_budget);
    uint32_t steps = static_cast<uint32_t>(std::ceil(cappedDt / cfg_.max_substep_seconds));
    steps = std::clamp(steps, 1u, 200u);
    const float subDt = cappedDt / static_cast<float>(steps);

    for (uint32_t i = 0; i < steps; ++i) {
        iter = singleSubstep(iter, eco, computeCost, subDt, is_user_active);
    }

    return iter;
}

common::MorphologyParams BiologyEngine::deriveMorphologyParams(
    const common::OrganismState& state,
    const common::EcologicalSignals& eco,
    float prev_overdrive_heat,
    float dt_seconds) noexcept
{
    common::MorphologyParams out{};
    const auto& p = state.physiology;
    const auto& m = state.morphology;
    const bool isDormant  = (state.current_behaviour == common::Behaviour::Dormant);
    const bool isOverdrive = (state.current_behaviour == common::Behaviour::Overdrive);
    const bool isStressed  = (state.current_behaviour == common::Behaviour::Stressed);
    const bool isRecovering = (state.current_behaviour == common::Behaviour::Recovering);

    out.archetype = state.archetype;
    out.behaviour = state.current_behaviour;

    // Smooth overdrive thermal decay so post-game cooldown remains visibly glowing
    const float safeDt = (finite(dt_seconds) && dt_seconds > 0.0f) ? std::min(dt_seconds, 5.0f) : 0.0f;
    const float prevHeat = clamp01(prev_overdrive_heat);
    const float targetHeat = isOverdrive ? 1.0f : (isDormant ? 0.0f : p.arousal * 0.20f);
    const float heatRate = isOverdrive ? 1.6f : 0.25f;
    out.overdrive_heat = clamp01(targetHeat + (prevHeat - targetHeat) * std::exp(-heatRate * safeDt));

    if (isDormant) {
        out.torso_mass      = std::clamp(0.28f + 0.30f * m.hypertrophy, 0.25f, 0.70f);
        out.shoulder_flare  = 0.08f;
        out.spine_hunch     = -0.80f;
        out.ridge_extension = 0.0f;
        out.armour_density  = clamp01(0.25f + 0.65f * m.resilience);
        out.eye_dilation    = 0.0f;
        out.eye_slant       = -1.0f;
        out.core_pulse_hz   = 0.18f;
        out.tremor_amp      = 0.0f;
        out.desaturation    = 1.0f;
        return out;
    }

    const float fuelScale = 0.35f + 0.65f * p.energy_reserve;
    out.torso_mass      = clamp01((0.30f + 0.60f * m.hypertrophy) * (0.65f + 0.35f * fuelScale) +
                                  0.12f * out.overdrive_heat);
    out.shoulder_flare  = clamp01(0.15f + 0.55f * m.hypertrophy +
                                  (isOverdrive ? 0.30f : 0.0f) -
                                  (isStressed ? 0.15f : 0.0f));
    out.spine_hunch     = std::clamp(
        (isOverdrive ? 0.85f : (isStressed ? -0.45f : (isRecovering ? -0.55f : 0.10f))) -
        0.55f * p.fatigue,
        -1.0f, 1.0f);
    out.ridge_extension = clamp01(
        0.10f + 0.35f * m.hypertrophy + 0.55f * out.overdrive_heat + 0.20f * p.arousal);
    out.armour_density  = clamp01(0.12f + 0.78f * m.resilience + (isStressed ? 0.15f : 0.0f));
    out.eye_dilation    = clamp01(
        0.35f + 0.45f * eco.novelty +
        (state.current_behaviour == common::Behaviour::Observing ? 0.30f : 0.0f) -
        (isOverdrive ? 0.20f : 0.0f));
    out.eye_slant       = std::clamp(
        (isOverdrive ? 0.90f : (isStressed ? 0.35f : 0.0f)) - 0.75f * p.fatigue,
        -1.0f, 1.0f);
    out.core_pulse_hz   = std::clamp(0.45f + 1.85f * p.arousal + 0.60f * out.overdrive_heat, 0.3f, 3.2f);
    out.tremor_amp      = clamp01(
        (isStressed ? 0.75f * p.allostatic_load : 0.0f) +
        (isOverdrive ? 0.25f * p.arousal : 0.0f));
    out.desaturation    = clamp01(0.45f * (1.0f - p.integrity));
    return out;
}

} // namespace prometheus::biology
