#pragma once

#include "prometheus/common/ComputeBudget.hpp"
#include "prometheus/common/HostObservation.hpp"
#include "prometheus/common/OrganismState.hpp"

namespace prometheus::biology {

struct BiologyConfig {
    // Energy dynamics (s^-1)
    float basal_energy_burn_rate{0.0030f};
    float tier_energy_burn_factor{0.0035f};
    float threat_energy_burn_factor{0.0100f};
    float base_trophic_gain_rate{0.0280f};
    float low_energy_threshold{0.22f};
    float critical_energy_threshold{0.08f};

    // Stamina & Fatigue dynamics (s^-1)
    float overdrive_stamina_drain_rate{0.055f};
    float exploring_stamina_drain_rate{0.015f};
    float stamina_refill_rate{0.065f};
    float overdrive_fatigue_rate{0.022f};
    float fatigue_recovery_rate{0.050f};

    // Arousal & Allostatic Load dynamics (s^-1)
    float arousal_rise_rate{0.85f};
    float arousal_decay_rate{0.35f};
    float load_rise_rate{0.55f};
    float load_decay_rate{0.14f};
    float starvation_load_weight{0.55f};

    // Integrity dynamics (s^-1)
    float critical_load_threshold{0.78f};
    float load_damage_rate{0.035f};
    float starve_damage_rate{0.055f};
    float heal_rate{0.025f};
    float heal_energy_threshold{0.35f};
    float heal_load_threshold{0.38f};

    // Slow morphological plasticity (s^-1)
    float hypertrophy_growth_rate{0.0045f};
    float hypertrophy_atrophy_rate{0.0015f};
    float resilience_hormesis_rate{0.0025f};
    float resilience_erosion_rate{0.0030f};

    // Sub-stepping bounds
    float max_substep_seconds{0.25f};
    float max_total_dt_seconds{30.0f};
};

/**
 * @brief Pure deterministic C++20 artificial biology engine.
 *
 * Updates fast PhysiologyState, slow MorphologyState, and continuous
 * MorphologyParams inside explicit ComputeBudget cost coupling.
 */
class BiologyEngine {
public:
    explicit BiologyEngine(const BiologyConfig& cfg = BiologyConfig{}) noexcept;

    [[nodiscard]] common::OrganismState step(
        const common::OrganismState& prev,
        const common::EcologicalSignals& eco,
        const common::ComputeBudget& active_budget,
        float dt_seconds,
        bool is_user_active = false) const noexcept;

    [[nodiscard]] static common::MorphologyParams deriveMorphologyParams(
        const common::OrganismState& state,
        const common::EcologicalSignals& eco,
        float prev_overdrive_heat,
        float dt_seconds) noexcept;

    [[nodiscard]] static bool validate_config(const BiologyConfig& cfg) noexcept;
    bool set_config(const BiologyConfig& cfg) noexcept;
    [[nodiscard]] const BiologyConfig& config() const noexcept { return cfg_; }

private:
    [[nodiscard]] common::OrganismState sanitizeState(const common::OrganismState& s) const noexcept;
    [[nodiscard]] common::OrganismState singleSubstep(
        const common::OrganismState& s,
        const common::EcologicalSignals& eco,
        float computeCost,
        float dt,
        bool is_user_active) const noexcept;

    BiologyConfig cfg_;
};

} // namespace prometheus::biology
