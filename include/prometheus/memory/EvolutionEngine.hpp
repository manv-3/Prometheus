#pragma once

#include "prometheus/common/EcologyMemory.hpp"
#include "prometheus/common/HostObservation.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <optional>

namespace prometheus::memory {

struct EvolutionConfig {
    float trait_plasticity_rate{0.0012f};     // s^-1 shift under selective pressure
    float baseline_adapt_rate{0.02f};         // Context baseline adaptation rate
    float expectancy_ewma_alpha{0.25f};       // Weight of newest episode on context expectancy
    float fatal_collapse_dwell_seconds{21600.0f}; // 6h unrecovered zero-integrity before Stage 2 Rebirth
    float rebirth_parent_trait_weight{0.60f};
    float rebirth_epigenetic_retention{0.50f};
};

/**
 * @brief Pure C++20 engine governing lifetime trait specialization (constrained by
 *        TraitProfile::kTraitConservationCap), context habituation/expectancies,
 *        episodic outcome scoring, and Stage 2 Cellular Rebirth.
 */
class EvolutionEngine {
public:
    explicit EvolutionEngine(const EvolutionConfig& cfg = EvolutionConfig{}) noexcept;

    /// Enforce bounds [kTraitMin, kTraitMax] and sum <= kTraitConservationCap (2.0).
    static void normalizeTraitProfile(common::TraitProfile& traits) noexcept;

    /// Slowly specialize traits toward current selective pressures while preserving budget cap.
    void consolidateTraits(
        common::OrganismState& state,
        const common::EcologicalSignals& eco,
        const common::HostObservation& obs,
        float dt_seconds) const noexcept;

    /// Adapt steady context baselines (skipped during active page-fault thrashing).
    void updateContextBaseline(
        common::ContextMemoryTable& table,
        const common::HostObservation& obs,
        float dt_seconds) const noexcept;

    /// Score a finished regime episode and fold it into the EWMA expectancy table.
    [[nodiscard]] common::EpisodeSummary finalizeEpisode(
        common::ContextMemoryTable& table,
        common::HostContext ctx,
        common::Behaviour behaviour,
        int64_t timestamp_s,
        float duration_s,
        float avg_kinetic,
        float peak_threat,
        float energy_delta,
        float integrity_delta) const noexcept;

    /// Check & execute Stage 2 Cellular Rebirth after prolonged fatal zero-integrity collapse.
    [[nodiscard]] bool evaluateRebirth(
        common::OrganismState& state,
        common::ContextMemoryTable& table,
        int64_t epoch_s,
        float dt_seconds,
        std::optional<common::LineageArchiveRecord>& outArchive) const noexcept;

    [[nodiscard]] const EvolutionConfig& config() const noexcept { return cfg_; }
    void setConfig(const EvolutionConfig& cfg) noexcept { cfg_ = cfg; }

private:
    EvolutionConfig cfg_;
};

} // namespace prometheus::memory
