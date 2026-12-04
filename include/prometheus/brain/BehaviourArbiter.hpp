#pragma once

#include "prometheus/common/EcologyMemory.hpp"
#include "prometheus/common/HostObservation.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <optional>

namespace prometheus::brain {

struct ActiveEmergencies {
    bool thermal_throttling{false};
    bool critical_battery{false};
    bool biological_collapse{false};

    [[nodiscard]] constexpr bool has_any() const noexcept {
        return thermal_throttling || critical_battery || biological_collapse;
    }
};

struct BehaviourArbiterConfig {
    // Layer 1: Dormant emergency hysteresis
    float integrity_dormant_enter{0.15f};
    float integrity_dormant_exit{0.30f};
    float energy_dormant_enter{0.05f};
    float energy_dormant_exit{0.22f};
    float thermal_headroom_exit{0.30f};
    float critical_battery_enter{0.05f};
    float critical_battery_exit{0.15f};

    // Layer 1: Stressed acute threat hysteresis
    float load_stress_enter{0.72f};
    float load_stress_exit{0.45f};
    float threat_stress_enter{0.75f};
    float threat_stress_exit{0.48f};

    // Overdrive (Rage Mode) readiness & safety gates
    float overdrive_min_energy{0.35f};
    float overdrive_min_stamina_enter{0.28f};
    float overdrive_min_stamina_exit{0.12f};
    float overdrive_max_fatigue_enter{0.72f};
    float overdrive_max_fatigue_exit{0.82f};
    float overdrive_min_integrity{0.50f};
    float overdrive_max_load{0.60f};
    float overdrive_min_kinetic{0.45f};

    // Minimum dwell times (seconds)
    float min_dwell_dormant{5.0f};
    float min_dwell_stressed{2.0f};
    float min_dwell_recovering{3.5f};
    float min_dwell_overdrive{3.0f};
    float min_dwell_foraging{3.0f};
    float min_dwell_observing{2.0f};
    float min_dwell_exploring{3.0f};
    float min_dwell_idle{1.5f};

    // Commitment hysteresis bonus added to current non-emergency state utility
    float stay_hysteresis_bonus{0.15f};
};

struct BehaviourDecision {
    common::Behaviour behaviour{common::Behaviour::Idle};
    bool              transition_occurred{false};
    common::Behaviour previous_behaviour{common::Behaviour::Idle};
    const char*       reason{"Default"};
    float             winning_utility{0.0f};

    ActiveEmergencies detected_emergencies{};
    ActiveEmergencies cleared_emergencies{};
};

/**
 * @brief Two-Layer Allostatic Behaviour Arbiter:
 *   Layer 1: Hard Survival Safety Shield (Dormant / Stressed, bypasses dwell)
 *   Layer 2: Drive-Weighted Utility Selector with Commitment Hysteresis & Memory Expectancy
 */
class BehaviourArbiter {
public:
    explicit BehaviourArbiter(const BehaviourArbiterConfig& cfg = BehaviourArbiterConfig{}) noexcept;

    [[nodiscard]] BehaviourDecision evaluate(
        const common::OrganismState& state,
        const common::EcologicalSignals& eco,
        const common::HostObservation& obs,
        const common::ContextMemoryTable& expectancies,
        const ActiveEmergencies& active_emergencies) const noexcept;

    bool set_config(const BehaviourArbiterConfig& cfg) noexcept;
    [[nodiscard]] const BehaviourArbiterConfig& config() const noexcept { return cfg_; }
    [[nodiscard]] static bool validate_config(const BehaviourArbiterConfig& cfg) noexcept;

private:
    [[nodiscard]] float minDwellFor(common::Behaviour b) const noexcept;
    [[nodiscard]] bool isCriticalBattery(const std::optional<common::HostObservation::BatteryInfo>& b) const noexcept;

    BehaviourArbiterConfig cfg_;
};

} // namespace prometheus::brain
