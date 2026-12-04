#include "prometheus/brain/BehaviourArbiter.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace prometheus::brain {

namespace {
bool finite(float v) noexcept { return std::isfinite(v); }
float clamp01(float v) noexcept { return finite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }
} // namespace

bool BehaviourArbiter::validate_config(const BehaviourArbiterConfig& cfg) noexcept {
    if (cfg.integrity_dormant_enter >= cfg.integrity_dormant_exit) return false;
    if (cfg.energy_dormant_enter >= cfg.energy_dormant_exit) return false;
    if (cfg.critical_battery_enter >= cfg.critical_battery_exit) return false;
    if (cfg.load_stress_exit >= cfg.load_stress_enter) return false;
    if (cfg.threat_stress_exit >= cfg.threat_stress_enter) return false;
    if (cfg.overdrive_min_stamina_exit >= cfg.overdrive_min_stamina_enter) return false;
    if (cfg.overdrive_max_fatigue_enter >= cfg.overdrive_max_fatigue_exit) return false;
    if (!finite(cfg.stay_hysteresis_bonus) || cfg.stay_hysteresis_bonus < 0.0f) return false;
    return true;
}

BehaviourArbiter::BehaviourArbiter(const BehaviourArbiterConfig& cfg) noexcept
    : cfg_(validate_config(cfg) ? cfg : BehaviourArbiterConfig{}) {}

bool BehaviourArbiter::set_config(const BehaviourArbiterConfig& cfg) noexcept {
    if (!validate_config(cfg)) return false;
    cfg_ = cfg;
    return true;
}

float BehaviourArbiter::minDwellFor(common::Behaviour b) const noexcept {
    switch (b) {
        case common::Behaviour::Dormant:    return cfg_.min_dwell_dormant;
        case common::Behaviour::Stressed:   return cfg_.min_dwell_stressed;
        case common::Behaviour::Recovering: return cfg_.min_dwell_recovering;
        case common::Behaviour::Overdrive:  return cfg_.min_dwell_overdrive;
        case common::Behaviour::Foraging:   return cfg_.min_dwell_foraging;
        case common::Behaviour::Observing:  return cfg_.min_dwell_observing;
        case common::Behaviour::Exploring:  return cfg_.min_dwell_exploring;
        case common::Behaviour::Idle:
        default:                            return cfg_.min_dwell_idle;
    }
}

bool BehaviourArbiter::isCriticalBattery(
    const std::optional<common::HostObservation::BatteryInfo>& b) const noexcept
{
    if (!b.has_value() || !b->is_discharging) return false;
    return b->is_low_battery || (b->level <= cfg_.critical_battery_enter);
}

BehaviourDecision BehaviourArbiter::evaluate(
    const common::OrganismState& state,
    const common::EcologicalSignals& eco,
    const common::HostObservation& obs,
    const common::ContextMemoryTable& expectancies,
    const ActiveEmergencies& active_emergencies) const noexcept
{
    const auto& p = state.physiology;
    const float energy    = clamp01(p.energy_reserve);
    const float stamina   = clamp01(p.stamina);
    const float fatigue   = clamp01(p.fatigue);
    const float arousal   = clamp01(p.arousal);
    const float load      = clamp01(p.allostatic_load);
    const float integrity = clamp01(p.integrity);
    const float hunger    = clamp01(p.hunger());
    const float dwell     = (finite(state.dwell_time_seconds) && state.dwell_time_seconds >= 0.0f)
                            ? state.dwell_time_seconds : 0.0f;

    const float threat   = clamp01(eco.threat_pressure);
    const float kinetic  = clamp01(eco.kinetic_intensity);
    const float nutrient = clamp01(eco.nutrient_availability);
    const float novelty  = clamp01(eco.novelty);

    // -------------------------------------------------------------------------
    // Layer 1A: Emergency Evaluation (Clear-then-Assert)
    // -------------------------------------------------------------------------
    ActiveEmergencies detected{};
    ActiveEmergencies cleared{};

    if (obs.thermal.has_value() && obs.thermal->is_throttling) {
        detected.thermal_throttling = true;
    } else if (active_emergencies.thermal_throttling &&
               obs.thermal.has_value() &&
               !obs.thermal->is_throttling &&
               obs.thermal->thermal_headroom >= cfg_.thermal_headroom_exit) {
        cleared.thermal_throttling = true;
    }

    if (isCriticalBattery(obs.battery)) {
        detected.critical_battery = true;
    } else if (active_emergencies.critical_battery && obs.battery.has_value()) {
        if (!obs.battery->is_discharging ||
            (!obs.battery->is_low_battery && obs.battery->level >= cfg_.critical_battery_exit)) {
            cleared.critical_battery = true;
        }
    }

    if (integrity <= cfg_.integrity_dormant_enter || energy <= cfg_.energy_dormant_enter) {
        detected.biological_collapse = true;
    } else if (active_emergencies.biological_collapse &&
               integrity >= cfg_.integrity_dormant_exit &&
               energy >= cfg_.energy_dormant_exit) {
        cleared.biological_collapse = true;
    }

    const bool thermActive = (active_emergencies.thermal_throttling && !cleared.thermal_throttling) || detected.thermal_throttling;
    const bool battActive  = (active_emergencies.critical_battery && !cleared.critical_battery) || detected.critical_battery;
    const bool bioActive   = (active_emergencies.biological_collapse && !cleared.biological_collapse) || detected.biological_collapse;
    const bool anyEmergency = thermActive || battActive || bioActive;

    BehaviourDecision decision{};
    decision.previous_behaviour   = state.current_behaviour;
    decision.detected_emergencies = detected;
    decision.cleared_emergencies  = cleared;

    // -------------------------------------------------------------------------
    // Layer 1B: Dormant Safety Shield
    // -------------------------------------------------------------------------
    if (state.current_behaviour == common::Behaviour::Dormant) {
        bool canExit = !anyEmergency &&
                       (dwell >= cfg_.min_dwell_dormant) &&
                       (integrity >= cfg_.integrity_dormant_exit) &&
                       (energy >= cfg_.energy_dormant_exit);
        if (obs.thermal.has_value() && obs.thermal->thermal_headroom < cfg_.thermal_headroom_exit) {
            canExit = false;
        }
        if (!canExit) {
            decision.behaviour = common::Behaviour::Dormant;
            decision.transition_occurred = false;
            decision.reason = "Retain Dormant: Active emergency or recovery threshold unmet";
            return decision;
        }
        // Wake directly into Recovering to stabilize softly
        decision.behaviour = common::Behaviour::Recovering;
        decision.transition_occurred = true;
        decision.reason = "Wake Dormant -> Recovering: Host & vital floors stabilized";
        return decision;
    }

    if (anyEmergency) {
        decision.behaviour = common::Behaviour::Dormant;
        decision.transition_occurred = true;
        decision.reason = detected.thermal_throttling ? "Emergency Dormant: Thermal throttling" :
                          detected.critical_battery   ? "Emergency Dormant: Critical battery" :
                                                        "Emergency Dormant: Biological collapse";
        return decision;
    }

    // -------------------------------------------------------------------------
    // Layer 1C: Stressed Threat Shield (Bypasses dwell on entry)
    // -------------------------------------------------------------------------
    if (state.current_behaviour == common::Behaviour::Stressed) {
        const bool loadOk     = load <= cfg_.load_stress_exit;
        const bool threatOk   = !eco.is_fresh || (threat <= cfg_.threat_stress_exit);
        const bool dwellOk    = dwell >= cfg_.min_dwell_stressed;
        if (!(loadOk && threatOk && dwellOk)) {
            decision.behaviour = common::Behaviour::Stressed;
            decision.transition_occurred = false;
            decision.reason = "Retain Stressed: Contention defense active";
            return decision;
        }
    } else {
        if (load >= cfg_.load_stress_enter || (eco.is_fresh && threat >= cfg_.threat_stress_enter)) {
            decision.behaviour = common::Behaviour::Stressed;
            decision.transition_occurred = true;
            decision.reason = "Enter Stressed: Hostile contention or acute allostatic strain";
            return decision;
        }
    }

    // -------------------------------------------------------------------------
    // Layer 1D: Overdrive Exhaustion & Protective De-escalation (Bypasses dwell)
    // -------------------------------------------------------------------------
    if (state.current_behaviour == common::Behaviour::Overdrive) {
        if (stamina <= cfg_.overdrive_min_stamina_exit ||
            fatigue >= cfg_.overdrive_max_fatigue_exit ||
            energy < 0.25f ||
            integrity < 0.40f) {
            decision.behaviour = common::Behaviour::Recovering;
            decision.transition_occurred = true;
            decision.reason = "Overdrive Exhaustion -> Recovering: Stamina depleted or fatigue ceiling";
            return decision;
        }
    }

    // -------------------------------------------------------------------------
    // Dwell Lock for Voluntary Utility Transitions
    // -------------------------------------------------------------------------
    if (dwell < minDwellFor(state.current_behaviour) &&
        state.current_behaviour != common::Behaviour::Dormant &&
        state.current_behaviour != common::Behaviour::Stressed) {
        decision.behaviour = state.current_behaviour;
        decision.transition_occurred = false;
        decision.reason = "Dwell Lock: Retaining active commitment";
        return decision;
    }

    // -------------------------------------------------------------------------
    // Layer 2: Allostatic Utility Arbiter
    // -------------------------------------------------------------------------
    const float expectancy = std::clamp(expectancies.at(eco.active_context).expectancy_ewma, -1.0f, 1.0f);
    // Negative expectancy (bad past outcomes in this context) dampens high-cost actions
    const float expectancyMod = 0.22f * expectancy;

    // 1. Recovering utility
    float uRecover = clamp01(
        0.55f * fatigue +
        0.45f * std::max(0.0f, 1.0f - integrity) +
        0.35f * std::max(0.0f, 0.35f - stamina) / 0.35f +
        (expectancy < -0.35f ? 0.15f : 0.0f));
    if (threat > 0.65f) uRecover *= 0.65f;

    // 2. Overdrive (Rage Mode) utility — strictly gated by physiological readiness
    const bool currentlyOverdrive = (state.current_behaviour == common::Behaviour::Overdrive);
    const float staminaReq = currentlyOverdrive ? cfg_.overdrive_min_stamina_exit : cfg_.overdrive_min_stamina_enter;
    const float fatigueMax = currentlyOverdrive ? cfg_.overdrive_max_fatigue_exit : cfg_.overdrive_max_fatigue_enter;
    const bool overdriveReady =
        energy >= cfg_.overdrive_min_energy &&
        stamina >= staminaReq &&
        fatigue <= fatigueMax &&
        integrity >= cfg_.overdrive_min_integrity &&
        load <= cfg_.overdrive_max_load &&
        kinetic >= cfg_.overdrive_min_kinetic;

    float uOverdrive = 0.0f;
    if (overdriveReady) {
        uOverdrive = clamp01(
            0.55f * kinetic +
            0.35f * arousal +
            0.15f * stamina +
            expectancyMod);
    }

    // 3. Foraging utility (trophic energy grazing)
    float uForage = 0.0f;
    if (nutrient > 0.20f && load < 0.55f) {
        uForage = clamp01(0.85f * hunger + 0.25f * nutrient - 0.25f * fatigue);
    }

    // 4. Observing utility (user interaction / novelty — yields to hunger when low on fuel)
    float uObserve = 0.0f;
    if (energy > 0.20f && load < 0.55f) {
        const float activeScore = obs.is_user_active ? 0.48f : 0.0f;
        const float hungerDamp  = 1.0f - 0.65f * hunger;
        uObserve = clamp01((std::max(activeScore, 0.65f * novelty) + 0.20f * arousal - 0.30f * fatigue) * hungerDamp);
    }

    // 5. Exploring utility (playful surplus locomotion)
    float uExplore = 0.0f;
    const bool batteryOk = !obs.battery.has_value() || (!obs.battery->is_discharging || obs.battery->level > 0.35f);
    if (eco.is_fresh && batteryOk && energy >= 0.55f && stamina >= 0.40f &&
        fatigue <= 0.45f && load <= 0.28f && threat <= 0.32f) {
        uExplore = clamp01(
            0.35f * (energy - 0.3f) +
            0.35f * nutrient +
            0.25f * novelty +
            expectancyMod);
    }

    // 6. Idle utility (baseline homeostatic equilibrium attractor)
    const float uIdle = clamp01(0.36f - 0.15f * hunger - 0.15f * fatigue);

    struct Candidate {
        common::Behaviour b;
        float             u;
        const char*       label;
    };

    std::array<Candidate, 6> candidates{{
        {common::Behaviour::Recovering, uRecover,   "Utility Arbiter: Recovering (debt/repair priority)"},
        {common::Behaviour::Overdrive,  uOverdrive, "Utility Arbiter: Overdrive (Rage Mode surge)"},
        {common::Behaviour::Foraging,   uForage,    "Utility Arbiter: Foraging (trophic fuel harvest)"},
        {common::Behaviour::Observing,  uObserve,   "Utility Arbiter: Observing (user/novelty focus)"},
        {common::Behaviour::Exploring,  uExplore,   "Utility Arbiter: Exploring (surplus vitality)"},
        {common::Behaviour::Idle,       uIdle,      "Utility Arbiter: Idle (homeostatic attractor)"},
    }};

    Candidate best = candidates.back();
    float bestScore = -1.0f;
    for (auto& c : candidates) {
        float score = c.u;
        // Apply commitment hysteresis ONLY when the candidate is still viable (> 0)
        if (c.b == state.current_behaviour && c.u > 0.0f) {
            score += cfg_.stay_hysteresis_bonus;
        }
        if (score > bestScore) {
            bestScore = score;
            best = c;
        }
    }

    decision.behaviour           = best.b;
    decision.transition_occurred = (best.b != state.current_behaviour);
    decision.reason              = best.label;
    decision.winning_utility     = bestScore;
    return decision;
}

} // namespace prometheus::brain
