# Roadmap and 3-Developer Plan

PROMETHEUS builds in two tracks:
1. **Completed Foundation Track (Phases 0–4 / UI Phase 5):** Proved the deterministic `Observe → Decide → Budget → Act` survival loop (`kContractVersion = 2`, 145 passing baseline unit tests).
2. **Ecological Organism Track (Phases E0–E4 — v2 Implemented):** Transformed the desktop-pet prototype into a self-adapting artificial organism (`kContractVersion = 3`, SQLite Schema v2) with 4D ecological perception, `Overdrive` (Rage Mode), continuous procedural anatomy (`QSGGeometryNode`), Adaptive Fullscreen Stealth, episodic memory, constrained trait evolution, and two-stage `CellularRebirth`.

**Strict Rule:** Never add ML or neural networks in the critical loop; every Phase E0–E4 step is backed by deterministic unit/replay tests and process-level benchmark verification.

---

## Team Ownership

| | Dev A: Perception & Memory | Dev B: Biology, Behaviour & Budget | Dev C: Embodiment, Core & Runtime |
|---|---|---|---|
| **Owns** | `sensory/`, `platform/windows/`, `memory/`, `scripts/benchmark.ps1` | `biology/`, `brain/`, `metabolism/` | `app/`, `core/`, `body/`, `ui/`, Scene Graph, CMake/Qt |
| **Focus** | Telemetry validity, SQLite Schema v2, process measurements | Ecological math, Utility Arbiter, Stealth/Self-Cost guard | `MorphologyRig`, `QSGGeometryNode`, thread safety |

---

## Part I — Completed Foundation Track (v1 Baseline)

- [x] **Phase 0:** Frozen `kContractVersion = 2` contracts, CMake presets, GoogleTest v1.15.2 (`FetchContent`)
- [x] **Phase 1:** `CpuMonitor` (Win32 PDH), `MemoryMonitor`, `SyntheticProvider`, `HomeostasisEngine`, `EmaFilter`, `PressureEstimator`, `ParticleSystem`, `SimulationThread`, `OrganismViewModel`
- [x] **Phase 2:** `SensorWorker`, `BehaviourFSM` (hysteresis + dwell), `Metabolism` (`QualityTier` 0–4 + hard clamp), SQLite `MemoryManager` v1
- [x] **Phase 3:** End-to-end dormancy (`0.2 Hz` heartbeat), SQLite transition/60s checkpoints, restart identity recovery
- [x] **Phase 4 / UI Phase 5:** `scripts/benchmark.ps1`, `scripts/stress-worker.ps1`, `scripts/demo-stress.ps1`, `--fixed-tier N`, `[D]` diagnostics panel, Mate-Engine `AnimationLayer.qml`, `CharacterPanel.qml`, `LocomotionEngine`
- [ ] **Remaining Verification:** Record formal multi-run process numbers in [benchmark-methodology.md](benchmark-methodology.md) and confirm [hackathon-checklist.md](hackathon-checklist.md)

---

## Part II — Ecological Organism Track (Phases E0–E4 Implemented)

### Phase E0: Contract Ratification · HARD GATE
- [ ] Capture and archive formal multi-run benchmark comparisons (`scripts/benchmark.ps1` across healthy, stressed, stealth, dormant)
- [x] Ratify and implement `kContractVersion = 3` in `include/prometheus/common/` (`HostObservation.hpp`, `OrganismState.hpp`, `ComputeBudget.hpp`, `OrganismSnapshot.hpp`, `EcologyMemory.hpp`)

### Phase E1: Ecological Perception & Self-Overhead Sensing (Dev A + Dev B)
- [x] **Dev A:** Extended `RealSensorProvider` (`platform/windows/`) with `SelfMonitor`, `MemoryMonitor` (commit + hard page faults), optional `GpuMonitor` (PDH 3D/Compute + DXGI VRAM), and `SystemContextMonitor` (`GetSystemPowerStatus`, `GetLastInputInfo`, `SHQueryUserNotificationState`, coarse `HostContext`)
- [x] **Dev A:** Added deterministic `"gaming-surge"`, `"gaming-stealth"`, `"memory-leak"`, `"nocturnal-idle"`, and `"gpu-missing"` scripts to `SyntheticProvider`
- [x] **Dev B:** Implemented `EcologicalClassifier` (`threat_pressure`, `kinetic_intensity`, `nutrient_availability`, `novelty`) with asymmetric EMA and steady-RAM habituation

### Phase E2: Causal Biology, Arousal Split & Utility Arbiter (Dev B)
- [x] **Dev B:** Implemented `BiologyEngine` (`biology/`) integrating `PhysiologyState` and slow `MorphologyState`
- [x] **Dev B:** Implemented `BehaviourArbiter` (`brain/`): Layer 1 Hard Survival Shield + Layer 2 Allostatic Utility Arbiter (`Recovering`, `Foraging`, `Idle`, `Observing`, `Exploring`, `Overdrive`)
- [x] **Dev B:** Upgraded `Metabolism` (`metabolism/`) with Self-Overhead Feedback Guard, `RenderMode::Stealth`, `RenderMode::CornerBadge`, and unconditional `HardLimits` clamp

### Phase E3: Procedural Anatomy, Batched Particles & Stealth Rendering (Dev C)
- [x] **Dev C:** Built pure C++20 `MorphologyRig` (`body/`) generating procedural geometry for genesis `BodyArchetype` (`Quadruped`, `Biped`, `SymbiontCore`) from `MorphologyParams`
- [x] **Dev C:** Built `OrganismBodyItem` (`ui/`, `QQuickItem` + `QSGGeometryNode`) rendering both the procedural body mesh and the live C++ `ParticleSystem` pool in batched Scene Graph draw calls
- [x] **Dev C:** Retired static SVG skin switching (`CharacterPanel.qml`) in favor of `ArchetypePanel.qml` and `RenderMode::Stealth` / `CornerBadge` in `Main.qml`
- [x] **Dev C:** Coupled `LocomotionEngine` stride cadence and crouch/prowl to `fatigue`, `hypertrophy`, `Overdrive`, and `RenderMode`

### Phase E4: Episodic Memory, Trait Specialization & Cellular Rebirth (Dev A + Dev B)
- [x] **Dev A:** Implemented SQLite Schema v2 (`MemoryManager.cpp`) with v1→v2 migration, 256-entry `episodes` ring buffer, and bounded `AsyncPersistenceWorker`
- [x] **Dev B:** Implemented EWMA `ContextExpectancy`, constrained 4-axis `TraitProfile` ($\sum t_i \le 2.0$), and Stage 2 `CellularRebirth` (`EvolutionEngine.cpp`)
- [x] **Validation:** 52/52 GoogleTest suites passing (`ctest --preset windows-mingw-debug`), including 100-hour Gaming Rig vs. Battery Laptop trait/morphology divergence test
