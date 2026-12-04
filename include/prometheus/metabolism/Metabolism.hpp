#pragma once

#include "prometheus/common/ComputeBudget.hpp"
#include "prometheus/common/HostObservation.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <optional>

namespace prometheus::metabolism {

struct TierBudget {
    common::ComputeBudget dormant;
    common::ComputeBudget survival;
    common::ComputeBudget reduced;
    common::ComputeBudget nominal;
    common::ComputeBudget optimal;
};

struct MetabolismConfig {
    float tierRestoreIntervalSeconds{3.0f};

    // Threat caps
    float threatCapTier4{0.28f};
    float threatCapTier3{0.48f};
    float threatCapTier2{0.68f};
    float threatCapTier1{0.85f};

    // Fullscreen GPU saturation threshold for RenderMode::Stealth
    float stealthGpuSaturationThreshold{0.85f};
    bool  allowCornerBadgeInLightFullscreen{true};

    // Self-overhead soft protection ceilings
    float selfCpuSoftCapPct{2.00f};
    float selfMemorySoftCapMb{140.0f};
};

/**
 * @brief Resource Management Engine: maps (HostObservation, EcologicalSignals, OrganismState)
 *        into hard-clamped ComputeBudget + RenderMode (including Zero-Contention Stealth).
 */
class Metabolism {
public:
    explicit Metabolism(
        const TierBudget& tiers = defaultTiers(),
        const MetabolismConfig& config = MetabolismConfig{}) noexcept;

    [[nodiscard]] common::ComputeBudget calculate(
        const common::HostObservation& host,
        const common::EcologicalSignals& ecology,
        const common::OrganismState& organism,
        float dt) noexcept;

    [[nodiscard]] common::QualityTier currentTier() const noexcept { return currentTier_; }
    [[nodiscard]] float secondsInTier() const noexcept { return secondsInTier_; }

    void setFixedTier(std::optional<common::QualityTier> tier) noexcept;
    [[nodiscard]] std::optional<common::QualityTier> fixedTier() const noexcept { return fixedTier_; }
    [[nodiscard]] bool isFixedMode() const noexcept { return fixedTier_.has_value(); }

    void setConfig(const MetabolismConfig& cfg) noexcept { config_ = cfg; }
    [[nodiscard]] const MetabolismConfig& config() const noexcept { return config_; }

    static TierBudget defaultTiers() noexcept;

private:
    [[nodiscard]] static common::QualityTier behaviourToTier(common::Behaviour behaviour) noexcept;
    [[nodiscard]] common::QualityTier threatCapTier(float threatPressure) const noexcept;
    [[nodiscard]] static common::QualityTier integrityCapTier(float integrity) noexcept;
    [[nodiscard]] common::QualityTier selfOverheadCapTier(const common::HostObservation& host) const noexcept;
    [[nodiscard]] static common::ComputeBudget clampToHardLimits(const common::ComputeBudget& proposed) noexcept;
    [[nodiscard]] const common::ComputeBudget& tierToBudget(common::QualityTier tier) const noexcept;

    TierBudget tiers_;
    MetabolismConfig config_;
    common::QualityTier currentTier_{common::QualityTier::Tier3_Nominal};
    float secondsInTier_{0.0f};
    std::optional<common::QualityTier> fixedTier_;
};

} // namespace prometheus::metabolism
