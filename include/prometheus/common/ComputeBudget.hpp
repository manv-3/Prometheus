#pragma once

#include <cstdint>

namespace prometheus::common {

/**
 * @brief Quality tiers 0 through 4 governing organism computational complexity.
 */
enum class QualityTier : uint8_t {
    Tier0_Dormant     = 0, // Emergency / Host Protection: minimum execution
    Tier1_Critical    = 1, // Severe resource constraints, degrade fast
    Tier2_Constrained = 2, // Moderate resource load
    Tier3_Nominal     = 3, // Baseline equilibrium operation
    Tier4_Optimal     = 4  // Host idle, unconstrained fidelity
};

/**
 * @brief Rendering expression mode decoupled from internal biology.
 *
 * Stealth allows the C++ BiologyEngine to continue experiencing Overdrive
 * while yielding 100% of GPU draw during saturated fullscreen gaming.
 */
enum class RenderMode : uint8_t {
    DormantFrozen = 0, // Zero animation loops; static collapsed geometry
    Stealth       = 1, // Zero-contention suspended render (exclusive fullscreen or GPU >= 85%)
    CornerBadge   = 2, // Minimal low-Hz corner presence during light fullscreen
    Reduced       = 3, // Coarse tessellation, no vascular shader
    Full          = 4  // Full procedural rig, vascular pulse, batched particles
};

/**
 * @brief Hard-clamped execution constraints dispatched to Body / Renderer / Runtime.
 */
struct ComputeBudget {
    QualityTier tier{QualityTier::Tier3_Nominal};
    RenderMode  render_mode{RenderMode::Full};

    uint32_t max_particles{300};
    uint32_t target_sim_hz{20};
    uint32_t target_render_hz{20};
    uint8_t  rig_tessellation_lod{2}; // 0 = minimal, 1 = reduced, 2 = smooth
    bool     enable_complex_physics{true};
    bool     enable_vascular_glow{true};
    bool     enable_locomotion{true};

    // Unconditional safety ceilings
    static constexpr uint32_t HARD_MAX_PARTICLES{1000};
    static constexpr uint32_t HARD_MAX_SIM_HZ{60};
    static constexpr uint32_t HARD_MAX_RENDER_HZ{60};
    static constexpr uint32_t HARD_MIN_SIM_HZ{1};
    static constexpr uint32_t HARD_MIN_RENDER_HZ{0}; // 0 allowed in Stealth / DormantFrozen
};

} // namespace prometheus::common
