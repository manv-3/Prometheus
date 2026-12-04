# Interfaces and Data Contracts

> **Status: RATIFIED & IMPLEMENTED (`kContractVersion = 3`).**  
> The authoritative C++20 headers live in [`include/prometheus/common/`](../include/prometheus/common/):  
> `HostObservation.hpp`, `OrganismState.hpp`, `ComputeBudget.hpp`, `OrganismSnapshot.hpp`, and `EcologyMemory.hpp`.  
> Any breaking change requires cross-module approval and bumping `kContractVersion`.

---

## 1. Cross-Cutting Rules

| Topic | Rule |
|---|---|
| **Time** | `std::chrono::steady_clock::time_point` for timestamps; `float` seconds for `dt`. Never use wall-clock time in simulation or control logic. |
| **Missing Data** | Never represent absent telemetry as `0.0f`. Every sensor field carries an explicit `bool valid` (or `std::optional`) and consumers renormalize weights or fall back conservatively. |
| **Error Handling** | Zero exceptions across hot-loop module boundaries. Use validity flags (`Metric`), clamped values, and explicit result structs (`LoadResult`, `SaveResult`) for SQLite I/O. |
| **Ownership & Threading** | Value types only across boundaries. `OrganismSnapshot` is immutable after creation (`std::shared_ptr<const OrganismSnapshot>`). Live engines never cross threads. |
| **Determinism** | `BiologyEngine`, `BehaviourArbiter`, `Metabolism`, and `MorphologyRig` are deterministic functions of `(inputs, state, dt, config)`. Any stochasticity must use an explicitly seeded PRNG. |
| **Bounds** | All normalized physiological/ecological scalars live in `[0.0f, 1.0f]` and are sanitized on ingress against `NaN`/`Inf`. `ComputeBudget` is unconditionally clamped by `HardLimits`. |

---

## 2. Target Value Contracts (`kContractVersion = 3` Proposal)

### 2.1 Enumerations & Ecological Context

```cpp
namespace prometheus::common {

enum class TelemetrySource : uint8_t { Real = 0, Synthetic = 1 };

enum class BodyArchetype : uint8_t {
    Quadruped    = 0, // Low-slung articulated hound/feline chassis
    Biped        = 1, // Upright sentinel chassis
    SymbiontCore = 2  // Floating bio-core with structural plates/tendrils
};

enum class HostContext : uint8_t {
    Unknown         = 0,
    DesktopIdle     = 1,
    Productivity    = 2,
    MediaPlayback   = 3,
    HighIntensity3D = 4  // Games, 3D rendering, high-throughput interactive graphics
};

enum class Behaviour : uint8_t {
    Dormant    = 0, // Cryptobiosis: minimal survival heartbeat
    Stressed   = 1, // Threatened / acute contention defense
    Recovering = 2, // Debt clearance, tissue repair, trait/memory consolidation
    Foraging   = 3, // Trophic grazing of safe host headroom
    Idle       = 4, // Homeostatic baseline equilibrium
    Observing  = 5, // Attentive tracking of user interaction / novelty
    Exploring  = 6, // High-surplus active locomotion
    Overdrive  = 7  // Rage Mode: high-arousal sympathetic surge + anabolic load
};

enum class QualityTier : uint8_t {
    Tier0_Dormant     = 0,
    Tier1_Critical    = 1,
    Tier2_Constrained = 2,
    Tier3_Nominal     = 3,
    Tier4_Optimal     = 4
};

enum class RenderMode : uint8_t {
    DormantFrozen = 0, // Zero animation timers; collapsed static frame
    Stealth       = 1, // Zero-contention hidden/suspended render (GPU >= 85% or exclusive fullscreen)
    CornerBadge   = 2, // Minimal low-Hz corner presence during light fullscreen
    Reduced       = 3, // Simplified geometry, no shaders/glow
    Full          = 4  // Full procedural rig, vascular pulse, batched particles
};

} // namespace prometheus::common
```

### 2.2 Sensory & Ecological Observations

```cpp
namespace prometheus::common {

template <typename T>
struct Metric {
    T    value{};
    bool valid{false}; // Absent/unprimed sensor is ALWAYS valid = false
};

struct HostObservation {
    std::chrono::steady_clock::time_point timestamp{};

    // System compute & memory contention
    Metric<float> cpu_load{};             // [0, 1] total logical CPU utilization
    Metric<float> ram_commit_ratio{};     // [0, 1] physical/commit memory pressure
    Metric<float> page_fault_rate_norm{}; // [0, 1] normalized hard page-fault pressure

    // Self-overhead monitoring (prevents self-induced host degradation)
    Metric<float> self_cpu_pct{};         // [0, 100] PROMETHEUS process CPU %
    Metric<float> self_private_ws_mb{};   // Private working set in MB

    // Optional hardware & GPU telemetry
    struct GpuInfo {
        float engine_3d_load{0.0f};       // [0, 1] PDH 3D engine utilization
        float engine_compute_load{0.0f};  // [0, 1] PDH Compute/CUDA utilization
        float vram_pressure{0.0f};        // [0, 1] Dedicated VRAM / budget ratio
    };
    std::optional<GpuInfo> gpu{std::nullopt};

    struct BatteryInfo {
        float level{1.0f};                // [0, 1]
        bool  is_discharging{false};
        bool  is_low_battery{false};
        bool  battery_saver{false};
    };
    std::optional<BatteryInfo> battery{std::nullopt};

    struct ThermalInfo {
        float thermal_headroom{1.0f};     // [0, 1], 0 = throttling limit
        bool  is_throttling{false};
    };
    std::optional<ThermalInfo> thermal{std::nullopt};

    // Privacy-safe user rhythm & fullscreen occlusion
    Metric<float> user_idle_seconds{};    // Seconds since last OS input (GetLastInputInfo)
    Metric<float> input_cadence{};        // [0, 1] smoothed interaction activity burst rate
    bool          is_user_active{false};
    bool          is_fullscreen_exclusive{false};
    bool          is_fullscreen_any{false};
    HostContext   foreground_context{HostContext::Unknown};
};

struct EcologicalSignals {
    float threat_pressure{0.0f};       // [0, 1] contention/thermal/self-cost danger
    float kinetic_intensity{0.0f};     // [0, 1] healthy high-flux 3D/interaction energy
    float nutrient_availability{0.0f}; // [0, 1] safe forageable headroom
    float novelty{0.0f};               // [0, 1] surprise relative to context baseline
    bool  is_fresh{false};
    HostContext active_context{HostContext::Unknown};
};

} // namespace prometheus::common
```

### 2.3 Biological, Morphological & Evolutionary State

```cpp
namespace prometheus::common {

struct PhysiologyState {
    float energy_reserve{0.85f};  // [0, 1] slow caloric fuel (drives derived hunger)
    float stamina{1.0f};          // [0, 1] acute kinetic burst capacity (capped by fatigue)
    float fatigue{0.0f};          // [0, 1] accumulated wear; clears only in Recovering/Dormant
    float arousal{0.20f};         // [0, 1] sympathetic activation (orthogonal to stress)
    float allostatic_load{0.0f};  // [0, 1] harmful physiological strain / stress
    float integrity{1.0f};        // [0, 1] structural health
};

struct MorphologyState {
    float hypertrophy{0.20f};     // [0, 1] slow muscular/structural build
    float resilience{0.10f};      // [0, 1] hormesis stress-hardiness & carapace density
};

struct TraitProfile {
    // Constrained by sum <= kTraitConservationCap (2.0f); each in [0.10f, 0.90f]
    float muscularity{0.50f};
    float hardiness{0.50f};
    float efficiency{0.50f};
    float sensitivity{0.50f};
    static constexpr float kTraitConservationCap = 2.0f;
};

struct OrganismState {
    uint64_t        lineage_id{1};
    uint32_t        generation{1};
    BodyArchetype   archetype{BodyArchetype::Quadruped};
    double          age_seconds{0.0};

    PhysiologyState physiology{};
    MorphologyState morphology{};
    TraitProfile    traits{};

    Behaviour       current_behaviour{Behaviour::Idle};
    float           dwell_time_seconds{0.0f};
    float           fatal_collapse_dwell_seconds{0.0f}; // Tracks Stage 2 Rebirth timer
};

} // namespace prometheus::common
```

### 2.4 Embodiment Parameters & Compute Budget

```cpp
namespace prometheus::common {

// Continuous rig targets derived deterministically from OrganismState + Behaviour
struct MorphologyParams {
    BodyArchetype archetype{BodyArchetype::Quadruped};
    float torso_mass{0.5f};        // [0, 1] breadth/volume (hypertrophy + energy)
    float shoulder_flare{0.2f};    // [0, 1] muscular shoulder/plate expansion
    float spine_hunch{0.0f};       // [-1, 1] negative = slumped fatigue; positive = predatory crouch
    float ridge_extension{0.0f};   // [0, 1] dorsal spikes / Overdrive crests
    float armour_density{0.1f};    // [0, 1] shell segmentation (resilience)
    float eye_dilation{0.5f};      // [0, 1] pupil dilation (curiosity/observing)
    float eye_slant{0.0f};         // [-1, 1] -1 = sleepy/fatigued, +1 = fierce Overdrive slit
    float core_pulse_hz{0.8f};     // Heartbeat pulse rate driven by arousal
    float tremor_amp{0.0f};        // [0, 1] stress shiver vs. energetic hum
    float desaturation{0.0f};      // [0, 1] 1.0 in Dormant
};

struct ComputeBudget {
    QualityTier tier{QualityTier::Tier3_Nominal};
    RenderMode  render_mode{RenderMode::Full};

    uint32_t max_particles{300};
    uint32_t target_sim_hz{20};
    uint32_t target_render_hz{20};
    uint8_t  rig_tessellation_lod{2};  // 0 = minimal, 1 = reduced, 2 = smooth spline
    bool     enable_vascular_glow{true};
    bool     enable_locomotion{true};

    // Unconditional Hard Limits
    static constexpr uint32_t HARD_MAX_PARTICLES{1000};
    static constexpr uint32_t HARD_MAX_SIM_HZ{60};
    static constexpr uint32_t HARD_MAX_RENDER_HZ{60};
    static constexpr uint32_t HARD_MIN_SIM_HZ{1};
    static constexpr uint32_t HARD_MIN_RENDER_HZ{0}; // 0 permitted in Stealth / DormantFrozen
};

struct OrganismSnapshot {
    uint64_t          sequence{0};
    HostObservation   observation{};
    EcologicalSignals ecology{};
    OrganismState     state{};
    MorphologyParams  morph_params{};
    ComputeBudget     budget{};

    float             sim_time_seconds{0.0f};
    uint32_t          active_particles{0};
    float             measured_sim_hz{0.0f};
    TelemetrySource   telemetry_source{TelemetrySource::Real};
    bool              dormant{false};
};

static constexpr int kTargetContractVersionV3 = 3; // Current repo header stays kContractVersion = 2

} // namespace prometheus::common
```

---

## 3. Target Module Interfaces (C++20 Pure Boundaries)

```cpp
// sensory/
class SensoryProvider {
public:
    virtual ~SensoryProvider() = default;
    virtual common::HostObservation latest() const = 0; // Thread-safe, non-blocking
};

// biology/
class EcologicalClassifier {
public:
    common::EcologicalSignals classify(
        const common::HostObservation& obs,
        const memory::ContextBaselineTable& baselines,
        float dt_seconds) noexcept;
};

class BiologyEngine {
public:
    common::OrganismState step(
        const common::OrganismState& prev,
        const common::EcologicalSignals& eco,
        const common::ComputeBudget& active_budget,
        float dt_seconds) const noexcept;
};

// brain/
class BehaviourArbiter {
public:
    BehaviourDecision evaluate(
        const common::OrganismState& state,
        const common::EcologicalSignals& eco,
        const common::HostObservation& obs,
        const memory::ContextExpectancyTable& expectancies,
        const ActiveEmergencies& emergencies) const noexcept;
};

// metabolism/
class ResourceManager {
public:
    common::ComputeBudget calculate(
        const common::HostObservation& obs,
        const common::EcologicalSignals& eco,
        const common::OrganismState& state,
        float dt_seconds) noexcept; // Always ends with clampToHardLimits()
};

// memory/
class EvolutionMemoryEngine {
public:
    void recordEpisode(const EpisodeSummary& ep) noexcept;
    void consolidateTraits(common::TraitProfile& traits, const common::OrganismState& state, float dt) noexcept;
    bool checkAndExecuteRebirth(common::OrganismState& state, const char* cause) noexcept;
};
```

---

## 4. Contract Invariants

1. **No Unclamped Output:** After `BiologyEngine::step`, every float inside `PhysiologyState`, `MorphologyState`, and `TraitProfile` is finite and within documented `[lo, hi]`, and $\sum \text{traits} \le \text{kTraitConservationCap}$.
2. **Hard Limits Supremacy:** `ResourceManager::calculate` unconditionally clamps outputs to `ComputeBudget::HARD_*`. If `render_mode == Stealth || DormantFrozen`, `target_render_hz == 0` and `max_particles == 0`.
3. **Self-Protection Guarantee:** If `obs.self_cpu_pct` or `obs.self_private_ws_mb` is valid and exceeds safety bounds, `ResourceManager` steps down `QualityTier` regardless of `Behaviour`.
4. **Snapshot Immutability:** Published `std::shared_ptr<const OrganismSnapshot>` objects are never mutated.

---

## 5. Change-Control Protocol

1. Modifying any header in `include/prometheus/common/` requires a PR labelled `contract-change`, approval across Sensory/Memory, Brain/Metabolism, and Body/UI owners, and bumping `kContractVersion`.
2. Until Phase E1 begins, `kContractVersion = 2` remains the authoritative compiled interface.
