#pragma once

#include "prometheus/common/HostObservation.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <array>
#include <cstdint>

namespace prometheus::common {

/**
 * @brief Per-context learned baseline and EWMA outcome expectancy.
 */
struct ContextBaselineEntry {
    float    baseline_cpu{0.25f};
    float    baseline_ram{0.40f};
    float    expectancy_ewma{0.0f}; // [-1.0, +1.0]: negative = past harm, positive = past thriving
    uint32_t exposure_count{0};
};

/**
 * @brief Fixed-capacity context profile table (indexed by HostContext 0..4).
 */
struct ContextMemoryTable {
    static constexpr std::size_t kContextCount = 5;
    std::array<ContextBaselineEntry, kContextCount> entries{};

    [[nodiscard]] const ContextBaselineEntry& at(HostContext ctx) const noexcept {
        const auto idx = static_cast<std::size_t>(ctx);
        return entries[idx < kContextCount ? idx : 0];
    }

    [[nodiscard]] ContextBaselineEntry& at(HostContext ctx) noexcept {
        const auto idx = static_cast<std::size_t>(ctx);
        return entries[idx < kContextCount ? idx : 0];
    }
};

/**
 * @brief Distilled episodic summary stored in the 256-slot SQLite ring buffer.
 */
struct EpisodeSummary {
    int64_t     timestamp_s{0};
    HostContext context{HostContext::Unknown};
    Behaviour   behaviour{Behaviour::Idle};
    float       duration_s{0.0f};
    float       avg_kinetic{0.0f};
    float       peak_threat{0.0f};
    float       energy_delta{0.0f};
    float       integrity_delta{0.0f};
    float       outcome_score{0.0f}; // [-1.0, +1.0]
};

/**
 * @brief Archived parent summary written when Stage 2 Cellular Rebirth occurs.
 */
struct LineageArchiveRecord {
    uint32_t     generation{1};
    int64_t      ended_epoch_s{0};
    double       lifespan_s{0.0};
    const char*  cause_of_death{"FatalCollapse"};
    float        final_hypertrophy{0.0f};
    float        final_resilience{0.0f};
    TraitProfile final_traits{};
};

} // namespace prometheus::common
