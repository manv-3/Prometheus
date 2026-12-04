# Testing Strategy

Goal: prove the causal chain **4D ecology → physiology & morphology → behaviour & expectancy → compute budget & stealth → measured workload**, and verify determinism, strict memory/CPU bounds, and persistence across restarts and rebirths.

---

## 1. Core Principles

- `biology/`, `brain/`, `metabolism/`, and `body/` (`MorphologyRig`, `ParticleSystem`) are pure C++20 logic tested headlessly without Qt UI or Win32 hardware handles.
- Synthetic telemetry (`SyntheticProvider`) feeds identical deterministic sequences to unit tests, replay tests, demos, and benchmarks.
- Every internal variable must have both a **bounds/sanitization test** (`NaN`/`Inf`/clamping) and a **causal-effect test** proving it changes behaviour, budget, or morphology.
- Fault injection and noisy boundary inputs are mandatory first-class tests.

---

## 2. Current Implemented Test Suites (145 Passing Tests, Baseline `kContractVersion = 2`)

Run via `ctest --preset windows-mingw-debug --output-on-failure`:
- `prometheus_brain_tests`: `test_ema_filter.cpp`, `test_pressure_estimator.cpp`, `test_homeostasis_engine.cpp`, `test_behaviour_fsm.cpp`
- `prometheus_body_tests`: `test_particle_system.cpp`
- `prometheus_metabolism_tests`: `test_metabolism.cpp`
- `prometheus_memory_tests`: `test_memory_manager.cpp`
- `prometheus_ui_tests`: `test_organism_viewmodel.cpp`, `test_locomotion_engine.cpp`

---

## 3. Target v2 Verification Matrix (Phases E1–E4)

### 3.1 Unit & Property Tests (Headless C++20)

| Subsystem | Required Tests |
|---|---|
| **Ecological Classifier** | Missing GPU/thermal/battery never read as zero (weights renormalize cleanly); steady RAM habituates while hard page-fault spikes and self-CPU overrun never habituate; `"gaming-surge"` raises `kinetic_intensity` while `"memory-leak"` raises `threat_pressure` |
| **Biology Engine** | All 6 `PhysiologyState` + 2 `MorphologyState` scalars remain in `[0, 1]` under extreme `dt` and `NaN`/`Inf` injection; `fatigue` caps max `stamina` (`1 - 0.65 * F`); `fatigue` clears only in `Recovering`/`Dormant`; higher `QualityTier` drains more `energy_reserve`; `hypertrophy` grows only when healthy & fueled |
| **Behaviour Arbiter** | Safety Shield bypasses dwell for emergencies; Utility Arbiter enforces minimum dwell + hysteresis staying bonus; **Overdrive Readiness Gate** enters `Overdrive` only when fueled/healthy and naturally exits via `stamina` exhaustion into `Recovering` |
| **Resource Manager** | `ComputeBudget` never exceeds `HardLimits` across exhaustive state grid; degrade is immediate and recovery steps 1 tier per interval; exclusive fullscreen or `gpu >= 85%` enforces `RenderMode::Stealth` (`target_render_hz == 0`, `max_particles == 0`); self-CPU/RSS overrun triggers step-down |
| **MorphologyRig & ParticleSystem** | Fixed capacity (`HARD_MAX_PARTICLES == 1000`), zero hot-path allocations, finite vertex coordinates for all 3 `BodyArchetype` variants across extreme `MorphologyParams` |
| **Evolution & Memory** | `TraitProfile` sum never exceeds `kTraitConservationCap (2.0)` and bounds `[0.10, 0.90]` hold; 256-slot `episodes` ring buffer overwrites cleanly without unbounded table growth; Stage 2 `CellularRebirth` fires only after prolonged zero-integrity dwell, increments `generation`, archives parent, and halves epigenetic priors |

### 3.2 Deterministic Replay & Long-Horizon Tests

| Test | Assertion |
|---|---|
| **Bitwise Replay** | Identical `(HostObservation, dt)` sequence yields identical `OrganismState`, `Behaviour`, `ComputeBudget`, and `MorphologyParams` |
| **No-Oscillation Guard** | Flapping telemetry around `Overdrive` / `Stressed` / `Dormant` boundaries produces bounded transitions obeying minimum dwell |
| **100-Hour Ecological Divergence** | Replaying a simulated "Gaming Rig" schedule vs. "Battery Ultrabook" schedule produces measurably divergent `TraitProfile` (`muscularity` vs. `efficiency`), distinct `hypertrophy`, and superior survival uptime compared to frozen-trait baseline |

### 3.3 Fault-Injection & Persistence Tests

- GPU/PDH counters unavailable (`valid=false`) or dropping mid-run
- Telemetry frozen / stale timestamps (`steady_clock` gap > staleness limit)
- SQLite Schema v1 → v2 automatic migration with existing checkpoint data preserved
- Corrupt or truncated SQLite file falls back cleanly to safe juvenile organism without crash
- Clean shutdown mid-transition (`Overdrive → Recovering`) restores identical `generation`, `lineage_id`, `archetype`, `morphology`, and `traits`

### 3.4 Process-Level Benchmarks & Fullscreen Stealth Verification

Using `scripts/benchmark.ps1` and Windows Performance Monitor (`perfmon`):
- Verify adaptive procedural `QSGGeometryNode` rig meets idle CPU and Private Working Set targets vs. fixed-tier baseline
- Verify `Dormant` executes `0` normal simulation ticks and `0` render frames
- Verify `RenderMode::Stealth` during active fullscreen 3D load executes `0` render draws and drops GPU usage to baseline `~0%` while C++ `BiologyEngine` still advances `stamina`/`fatigue`/`hypertrophy`
