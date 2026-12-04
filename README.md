# PROMETHEUS

> *An ecological artificial-life organism that inhabits its host, adapts its biology and procedural body over time, and survives within measurable computational limits.*

PROMETHEUS is a Windows desktop artificial organism built with **C++20**, **CMake**, **Qt 6 Scene Graph (`QSGGeometryNode`) / QML**, and **SQLite WAL**. Rather than acting as a static system monitor or SVG desktop pet, it perceives a 4-dimensional host ecology (`threat_pressure`, `kinetic_intensity`, `nutrient_availability`, `novelty`), separates sympathetic **arousal** (`Overdrive` / Rage Mode) from harmful **allostatic load** (stress), grows physical **hypertrophy** and **resilience** through lived workloads, specializes its constrained 4-axis traits over time, yields 0% GPU via **Adaptive Fullscreen Stealth** during saturated 3D games, and persists episodic memory and two-stage lineage rebirths across restarts.

---

## Status (`kContractVersion = 3`, SQLite Schema v2)

| Area | Status | Notes |
|---|---|---|
| Shared contracts (`include/prometheus/common/`) | Implemented (`kContractVersion = 3`) | `HostObservation`, `EcologicalSignals`, `OrganismState`, `MorphologyParams`, `ComputeBudget`, `OrganismSnapshot`, `EcologyMemory` |
| Perception (`src/sensory/`, `src/platform/windows/`) | Implemented | Win32 PDH CPU, RAM commit & hard page faults, PDH GPU 3D/Compute + DXGI VRAM, `SelfMonitor`, `GetLastInputInfo`, fullscreen & context classification, `SyntheticProvider` (`gaming-surge`, `gaming-stealth`, `memory-leak`, `nocturnal-idle`, `gpu-missing`) |
| Biology (`src/biology/`) | Implemented | Deterministic sub-stepped `BiologyEngine` (`energy_reserve`, `stamina`, `fatigue`, `arousal`, `allostatic_load`, `integrity`, `hypertrophy`, `resilience`, `MorphologyParams`) |
| Brain (`src/brain/`) | Implemented | 4D `EcologicalClassifier` with habituation, `EmaFilter`, Two-Layer `BehaviourArbiter` (Survival Shield + Utility Arbiter with `Overdrive` & `Foraging`) |
| Resource Management (`src/metabolism/`) | Implemented | `Metabolism` with `RenderMode::Stealth` / `CornerBadge`, Self-Overhead Guard, asymmetric pacing, unconditional `HardLimits` |
| Embodiment (`src/body/`, `src/ui/`, `resources/qml/`) | Implemented | C++ `MorphologyRig` (`Quadruped`, `Biped`, `SymbiontCore`), `ParticleSystem`, batched `QSGGeometryNode` (`OrganismBodyItem`), `LocomotionEngine`, `Main.qml`, `ArchetypePanel.qml` |
| Memory & Evolution (`src/memory/`) | Implemented | SQLite Schema v2 (v1→v2 migration, 256-entry `episodes` ring buffer, `lineage_archive`), `EvolutionEngine` (constrained traits $\sum t_i \le 2.0$, Stage 2 `CellularRebirth`) |
| Validation (`tests/`, `scripts/`) | Verified | **52/52 GoogleTest suites passing** (`ctest --preset windows-mingw-debug`); formal multi-run `scripts/benchmark.ps1` archival `TBD` |

---

## The one proof

Under rising host pressure, PROMETHEUS:

1. **reduces its own computational work** (lowering `target_sim_hz`, `target_render_hz`, `max_particles`, and animation complexity),
2. **preserves its identity** across dormancy and restarts via SQLite checkpoints, and
3. **resumes normal activity** via staged recovery when host conditions stabilize.

See [NORTHSTAR.md](NORTHSTAR.md) for the full thesis and decision filter.

## What it is / is not

| It is | It is not |
|---|---|
| A resource-aware artificial-life runtime with an animated desktop body | A pure decorative skin disconnected from host budget |
| A feedback loop: sense → decide → budget → act | A passive CPU/RAM dashboard |
| Deterministic by default, bounded, and unit-tested | An LLM chatbot or ML loop in the critical path |
| Expressive while obeying `ComputeBudget` and true `Dormant` stops | A claim of biological life or consciousness |

---

## Architecture at a glance

```text
 Host (Windows PDH / RAM) ──► Sensory ──► Brain ──► Metabolism ──► Body ──► OrganismSnapshot ──► Qt/QML UI
                                 ▲          │            │                        │                 │
                                 │          ▼            ▼                        ▼                 ▼
                            Synthetic   Memory (SQLite): identity,         LocomotionEngine   AnimationLayer
                            Telemetry   events, checkpoints                (view-layer only)  CharacterPanel
```

- **Perception (`src/sensory/`, `src/platform/windows/`):** collects host CPU, RAM commit & page faults, optional GPU/VRAM, self-overhead, battery, user idle cadence, and fullscreen context with explicit `Metric<T>{value, valid}` flags and `steady_clock` timestamps.
- **Biology (`src/biology/`):** pure C++20 `BiologyEngine` integrating fast physiology (`energy_reserve`, `stamina`, `fatigue`, `arousal`, `allostatic_load`, `integrity`) and slow morphology (`hypertrophy`, `resilience`).
- **Brain (`src/brain/`):** pure C++20 `EcologicalClassifier` (4D ecological umwelt) and Two-Layer `BehaviourArbiter` (`Dormant`, `Stressed`, `Recovering`, `Foraging`, `Idle`, `Observing`, `Exploring`, `Overdrive`).
- **Metabolism (`src/metabolism/`):** maps ecological signals, physiology, and fullscreen state into `QualityTier`, `RenderMode` (`Full`, `Reduced`, `CornerBadge`, `Stealth`, `DormantFrozen`), and `HardLimits`.
- **Body & UI (`src/body/`, `src/ui/`, `resources/qml/`):** `MorphologyRig`, `ParticleSystem`, `OrganismBodyItem` (`QSGGeometryNode`), `LocomotionEngine`, `Main.qml`, and `ArchetypePanel.qml`.
- **Memory (`src/memory/`):** `EvolutionEngine` and SQLite Schema v2 persistence (`MemoryManager` + async worker).
- **Core (`src/core/`):** `RuntimeCoordinator`, `RuntimeScheduler`, and `SimulationThread` publish immutable `OrganismSnapshot` instances via queued signals.

---

## Procedural Body, Stealth & Controls

- **Genesis Archetypes & Procedural Rig:** Choose between **Quadruped Sentinel**, **Biped Vanguard**, or **Symbiont Core** (`[C]`), rendered via batched `QSGGeometryNode` triangles and real `ParticleSystem` physics (`MorphologyRig` + `OrganismBodyItem`).
- **Rage Mode (`Overdrive`) & Adaptive Fullscreen Stealth:** High `kinetic_intensity` with healthy internal reserves triggers an aggressive crouched stance, dorsal ridges, and core glow until `stamina` exhausts into `Recovering`. Under exclusive fullscreen or GPU `>= 85%`, `RenderMode::Stealth` suspends rendering (`0%` GPU draw) while C++ biology keeps running and reveals post-battle hypertrophy on return.
- **Autonomous desktop locomotion (`LocomotionEngine`):** patrols across the desktop work area scaled by `QualityTier`, `fatigue`, and `arousal`, supports damped drag spring sway, monitor edge-peek, taskbar sitting, and cursor gaze.

### Keyboard & Mouse Controls

| Input | Action |
|---|---|
| **Left-drag** | Reposition organism anywhere on screen (with spring sway, edge-peek, and taskbar sitting) |
| **`C`** or hover **`Form [C]`** pill | Open/close **Archetype & Trait Inspector** (`ArchetypePanel.qml`) |
| **`M`** or hover **`Move [M]`** pill | Toggle autonomous desktop walking on/off (persisted via `QSettings`) |
| **`D`** or **Right-click** | Toggle **Developer Diagnostics Panel** (Physiology, Morphology, 4D Ecology, Host & Self telemetry) |
| **`Q`** or hover **`Quit`** pill | Exit PROMETHEUS cleanly |
| **`Esc`** | Close open overlay panels |

---

## Building and Running

Prerequisites and setup details: [DEVCONTEXT.md](DEVCONTEXT.md).

### Qt 6 MinGW Kit (configured preset)

```powershell
# Configure, build, and run tests
cmake --preset windows-mingw-debug
cmake --build --preset windows-mingw-debug
ctest --preset windows-mingw-debug --output-on-failure

# Launch interactive desktop organism (or double-click run.bat)
.\run.bat --synthetic --synthetic-curve gaming-surge
```

### MSVC Kit

```powershell
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug --output-on-failure
```

### Runtime Flags & Validation Scripts

- `--synthetic` — use scripted `SyntheticProvider` telemetry (displays `[SYN]` badge in UI).
- `--synthetic-curve <name>` — select scripted curve (default `gaming-surge`; also `gaming-stealth`, `memory-leak`, `nocturnal-idle`, `ramp-up`, `plateau-high`, etc.).
- `--fixed-tier <0..4>` — pin `Metabolism` to a constant `QualityTier` for fixed-complexity benchmark baselines.
- `.\scripts\benchmark.ps1` — process CPU / working-set harness comparing adaptive vs. fixed-complexity runs (`REQ-BENCH-01`).
- `.\scripts\demo-stress.ps1` — structured Survival Test demonstration script using bounded `scripts\stress-worker.ps1`.

---

## Repository Layout

```text
Prometheus/
├── CMakeLists.txt  CMakePresets.json  run.bat
├── README.md  NORTHSTAR.md  AGENTCONTEXT.md  DEVCONTEXT.md  CONTRIBUTING.md
├── .kiro/                  # Kiro steering, specs, and workflow hooks
├── prometheus-docs/        # Architecture, contracts, model, animation spec, methodology, roadmap
├── include/prometheus/     # Public module headers (common/, biology/, brain/, metabolism/, body/, sensory/, memory/, core/, ui/, platform/windows/)
├── src/                    # C++20 implementations matching include/prometheus/ + app/main.cpp
├── resources/qml/          # QML views (Main.qml, ArchetypePanel.qml)
├── scripts/                # PowerShell benchmark & Survival Test stress scripts
└── tests/                  # GoogleTest suites (sensory, biology, brain, body, metabolism, memory, ui)
```

---

## Documentation Index

| Document | Purpose |
|---|---|
| [NORTHSTAR.md](NORTHSTAR.md) | Thesis, success criteria, non-goals, decision filter |
| [AGENTCONTEXT.md](AGENTCONTEXT.md) | Rules and context for AI coding agents |
| [DEVCONTEXT.md](DEVCONTEXT.md) | Onboarding, setup, workflow, roles, status board |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Branching, commits, PR checklist |
| [prometheus-docs/architecture.md](prometheus-docs/architecture.md) | Subsystems, threading, update loop, dormancy, persistence |
| [prometheus-docs/interfaces.md](prometheus-docs/interfaces.md) | Shared data contracts and change-control protocol |
| [prometheus-docs/organism-model.md](prometheus-docs/organism-model.md) | Variables, equations, state machine, adaptation vs evolution |
| [prometheus-docs/animation-spec.md](prometheus-docs/animation-spec.md) | Mate-Engine–inspired animation state machine, locomotion, and character selector |
| [prometheus-docs/benchmark-methodology.md](prometheus-docs/benchmark-methodology.md) | How process-level performance claims are measured |
| [prometheus-docs/testing-strategy.md](prometheus-docs/testing-strategy.md) | Unit, integration, fault-injection, CI |
| [prometheus-docs/roadmap.md](prometheus-docs/roadmap.md) | Phases, 3-developer split, progress, exit criteria |
| [prometheus-docs/demo-script.md](prometheus-docs/demo-script.md) | The "Survival Test" demonstration |
| [prometheus-docs/hackathon-checklist.md](prometheus-docs/hackathon-checklist.md) | Unverified event requirements to confirm |
| [prometheus-docs/risks.md](prometheus-docs/risks.md) | Risk register |
| [prometheus-docs/decisions.md](prometheus-docs/decisions.md) | Decision log and ADRs |
| [prometheus-docs/glossary.md](prometheus-docs/glossary.md) | Terminology |

---

## Team

| Role | Owns |
|---|---|
| Dev A: Senses & Memory | `sensory/`, `platform/windows/`, `memory/`, benchmark tooling |
| Dev B: Brain & Metabolism | `brain/`, `metabolism/` |
| Dev C: Body, UI & Runtime (integration lead) | `app/`, `core/`, `body/`, `ui/`, CMake/Qt setup |

## License

To be decided before first public release.
