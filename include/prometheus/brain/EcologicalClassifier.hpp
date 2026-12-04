#pragma once

#include "prometheus/common/EcologyMemory.hpp"
#include "prometheus/common/HostObservation.hpp"
#include "prometheus/brain/EmaFilter.hpp"

namespace prometheus::brain {

struct EcologicalClassifierConfig {
    // Threat pressure weights (renormalized over valid signals)
    float weight_cpu_threat{0.25f};
    float weight_ram_contention{0.40f};
    float weight_thermal{0.20f};
    float weight_gpu_vram{0.15f};

    // Asymmetric EMA smoothing constants (seconds)
    float threat_tau_up{0.75f};
    float threat_tau_down{2.50f};
    float kinetic_tau{0.70f};
    float nutrient_tau{1.50f};
    float novelty_fast_tau{0.80f};
    float novelty_slow_tau{12.0f};

    // Self-overhead soft safety thresholds (self-throttling guard)
    float self_cpu_soft_cap_pct{2.00f};
    float self_memory_soft_cap_mb{140.0f};

    // Gaming CPU discount (when healthy HighIntensity3D runs without RAM thrash/thermal danger)
    float healthy_3d_cpu_discount{0.55f};
    float fallback_threat{0.35f};
};

/**
 * @brief Decomposes HostObservation into the 4D Ecological Umwelt:
 *        (threat_pressure, kinetic_intensity, nutrient_availability, novelty).
 *
 * Pure deterministic C++20; handles missing sensors without treating them as zero.
 */
class EcologicalClassifier {
public:
    explicit EcologicalClassifier(const EcologicalClassifierConfig& cfg = EcologicalClassifierConfig{}) noexcept;

    [[nodiscard]] common::EcologicalSignals classify(
        const common::HostObservation& obs,
        const common::ContextMemoryTable& baselines,
        float dt_seconds) noexcept;

    void reset() noexcept;

    [[nodiscard]] const EcologicalClassifierConfig& config() const noexcept { return cfg_; }

private:
    EcologicalClassifierConfig cfg_;

    EmaFilter threat_ema_;
    EmaFilter kinetic_ema_;
    EmaFilter nutrient_ema_;
    EmaFilter fast_activity_ema_;
    EmaFilter slow_activity_ema_;
    EmaFilter novelty_ema_;

    common::HostContext prev_context_{common::HostContext::Unknown};
    bool has_prev_context_{false};
};

} // namespace prometheus::brain
