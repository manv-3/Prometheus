#pragma once

#include <algorithm>
#include <cstdint>

namespace prometheus::common {

/**
 * @brief Genesis anatomical body plan chosen at organism birth/rebirth.
 */
enum class BodyArchetype : uint8_t {
    Quadruped    = 0,
    Biped        = 1,
    SymbiontCore = 2
};

/**
 * @brief High-level ecological behavioural modes (kContractVersion = 3).
 */
enum class Behaviour : uint8_t {
    Dormant    = 0, // Cryptobiosis: minimal survival heartbeat
    Stressed   = 1, // Defensive contention / acute threat response
    Recovering = 2, // Debt clearance, tissue repair, memory/trait consolidation
    Foraging   = 3, // Trophic grazing of safe host compute headroom
    Idle       = 4, // Homeostatic baseline equilibrium
    Observing  = 5, // Attentive tracking of user cadence / novelty
    Exploring  = 6, // Active surplus locomotion
    Overdrive  = 7  // Rage Mode: high-arousal sympathetic surge + anabolic growth
};

/**
 * @brief Fast physiological drives updated every simulation tick ([0.0f, 1.0f]).
 */
struct PhysiologyState {
    float energy_reserve{0.85f};  // Long-term caloric store
    float stamina{1.0f};          // Acute burst buffer (capped by fatigue)
    float fatigue{0.0f};          // Metabolic debt; clears only in Recovering / Dormant
    float arousal{0.20f};         // Sympathetic activation (orthogonal to stress)
    float allostatic_load{0.0f};  // Harmful physiological stress
    float integrity{1.0f};        // Structural health

    /// Derived hunger signal [0.0f, 1.0f] (no independent state variable).
    [[nodiscard]] constexpr float hunger() const noexcept {
        constexpr float kSatiatedThreshold = 0.70f;
        const float ratio = energy_reserve / kSatiatedThreshold;
        return std::clamp(1.0f - ratio, 0.0f, 1.0f);
    }

    /// Derived homeostatic stability [0.0f, 1.0f].
    [[nodiscard]] constexpr float internal_stability() const noexcept {
        return std::clamp(integrity * (1.0f - allostatic_load), 0.0f, 1.0f);
    }
};

/**
 * @brief Slow phenotypic morphology accumulated over hours/weeks ([0.0f, 1.0f]).
 */
struct MorphologyState {
    float hypertrophy{0.20f}; // Structural / muscular build
    float resilience{0.10f};  // Hormesis stress-hardiness & carapace density
};

/**
 * @brief Constrained 4-axis lifetime trait specialization.
 *
 * Sum of all traits is strictly bounded by kTraitConservationCap (2.0f)
 * so the organism must specialize to its host niche rather than maxing every stat.
 */
struct TraitProfile {
    float muscularity{0.50f};
    float hardiness{0.50f};
    float efficiency{0.50f};
    float sensitivity{0.50f};

    static constexpr float kTraitConservationCap = 2.0f;
    static constexpr float kTraitMin = 0.10f;
    static constexpr float kTraitMax = 0.90f;
};

/**
 * @brief Complete biological & behavioural state of a single PROMETHEUS organism.
 */
struct OrganismState {
    uint64_t        lineage_id{1};
    uint32_t        generation{1};
    BodyArchetype   archetype{BodyArchetype::Quadruped};
    double          age_seconds{0.0};
    uint32_t        total_rebirths{0};

    PhysiologyState physiology{};
    MorphologyState morphology{};
    TraitProfile    traits{};

    Behaviour       current_behaviour{Behaviour::Idle};
    float           dwell_time_seconds{0.0f};
    float           fatal_collapse_dwell_seconds{0.0f};
};

/**
 * @brief Continuous morphological parameters driving the procedural Scene Graph rig.
 */
struct MorphologyParams {
    BodyArchetype archetype{BodyArchetype::Quadruped};
    float         torso_mass{0.5f};      // [0, 1] breadth/mass
    float         shoulder_flare{0.2f};  // [0, 1] upper plate / deltoid width
    float         spine_hunch{0.0f};     // [-1, 1] fatigue slump (-) vs predatory crouch (+)
    float         ridge_extension{0.0f}; // [0, 1] dorsal spikes / Overdrive crest
    float         armour_density{0.1f};  // [0, 1] outer shell segmentation
    float         eye_dilation{0.5f};    // [0, 1] pupil aperture
    float         eye_slant{0.0f};       // [-1, 1] sleepy (-) vs fierce Overdrive slit (+)
    float         core_pulse_hz{0.8f};   // Heartbeat pulse rate
    float         tremor_amp{0.0f};      // [0, 1] stress shiver / energetic vibration
    float         desaturation{0.0f};    // [0, 1] greyscale collapse in Dormant
    float         overdrive_heat{0.0f};  // [0, 1] lingering Rage glow / cooldown heat
    Behaviour     behaviour{Behaviour::Idle};
};

} // namespace prometheus::common
