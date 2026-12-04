# Decision Log

Lightweight ADR log. Add an entry whenever a choice affects a contract, dependency, thread, persistent format or public claim.

## Open / Resolved decisions

| # | Decision | Options | Current Resolution | Owner | Status |
|---|---|---|---|---|---|
| D1 | `Behaviour` naming (v1 vs v2) | v1 (`Dormant..Stressed`) vs v2 ecological (`Dormant, Stressed, Recovering, Foraging, Idle, Observing, Exploring, Overdrive`) | `kContractVersion = 2` active in code; v2 8-state enum ratified in [interfaces.md](interfaces.md) (`kTargetContractVersionV3`) for Phase E2 | B | Decided (v2 planned) |
| D2 | Where smoothed perception lives | In `OrganismState` vs `EcologicalSignals` | `EcologicalClassifier` computes 4D `EcologicalSignals` (`threat_pressure`, `kinetic_intensity`, `nutrient_availability`, `novelty`) consumed by Biology, Behaviour & ResourceManager | B | Decided (v2 planned) |
| D3 | Error reporting | Exceptions vs validity flags vs explicit result types | `Metric<T>{value, valid}` for sensors; `LoadResult`/`SaveResult` for Memory I/O; zero exceptions in hot loop | All | Decided |
| D4 | Snapshot publication | `shared_ptr<const T>` + queued signal vs atomic swap | `std::shared_ptr<const OrganismSnapshot>` via `Qt::QueuedConnection` | C | Decided |
| D5 | Telemetry sources (v1 vs v2) | CPU/RAM only vs multi-signal Windows PDH + self-cost + context | v1: PDH CPU + `GlobalMemoryStatusEx`. v2: add PDH GPU 3D/VRAM, page faults, self-CPU/RSS, `GetLastInputInfo`, `SHQueryUserNotificationState` | A | Decided (v2 planned) |
| D6 | SQLite integration | Amalgamation vs vcpkg vs Qt SQL | Direct `sqlite3` (`SQLite3` package or MinGW opt `sqlite3`); Schema v2 WAL migration specified in [architecture.md](architecture.md) | A | Decided |
| D7 | Qt version pin | Qt 6 LTS release | Qt 6 (`6.12.0` MinGW kit configured in `CMakePresets.json`) | C | Decided |
| D8 | Test framework / package manager | GoogleTest via FetchContent vs vcpkg | GoogleTest `v1.15.2` via CMake `FetchContent` | C | Decided |
| D9 | Integrity / Health causal role | Caps max tier vs drives collapse + rebirth | Caps max `QualityTier`, triggers Stage 1 `Dormant` collapse, and gates Stage 2 `CellularRebirth` after prolonged fatal deficit | B | Decided (v2 planned) |
| D10 | Simulation threading | Worker thread vs QTimer on worker | Dedicated `std::thread` in `SimulationThread` + async Persistence Worker for SQLite v2 | C / A | Decided |
| D11 | Config format for thresholds/tiers | JSON vs TOML vs C++ config structs | C++ config structs with validated bounds and compiled defaults (external reload deferred) | B / C | Decided |
| D12 | Logging approach | Qt logging vs custom rate-limited logger | Qt `qInfo` / `qWarning` / `qCritical` with rate limiting | C | Open (minimal) |

---

## Decided

| # | Date | Decision | Rationale |
|---|---|---|---|
| 1 | 2026-11-15 | C++20 + Qt 6/QML + SQLite; Python only for offline experiments | Avoids browser runtime overhead; deterministic native performance |
| 2 | 2026-11-15 | Deterministic controller first; no ML/LLM in critical loop | Baseline survival and adaptation must be provable, bounded, and interpretable |
| 3 | 2026-11-15 | Observe / Decide / Budget / Execute separation | Prevents telemetry or UI frame pacing from corrupting biological simulation |
| 4 | 2026-11-15 | Split work across three devs by module ownership | Enables parallel progress ([roadmap.md](roadmap.md)) |
| 5 | 2026-11-25 | Keep Mate-Engine–inspired UI prototype isolated in `src/ui/`, `resources/qml/` | Kept `kContractVersion = 2` stable during Phase 1–5 MVP delivery |
| 6 | 2026-12-04 | **4D Ecological Umwelt over 1D Scalar Pressure** | 1D pressure cannot tell toxic RAM thrashing apart from healthy 3D gaming; splitting into `threat_pressure`, `kinetic_intensity`, `nutrient_availability`, and `novelty` enables true context interpretation without threshold macros |
| 7 | 2026-12-04 | **Split `arousal` from `allostatic_load` + `stamina` from `fatigue`** | Separates positive sympathetic excitation (`Overdrive`/Rage) from harmful stress, and creates realistic burst exertion → exhaustion → recovery cycles |
| 8 | 2026-12-04 | **Genesis Base Archetypes (`Quadruped`, `Biped`, `SymbiontCore`) + Procedural `QSGGeometryNode` Rig** | Replaces static SVG skin switching (`CharacterPanel.qml`) so `hypertrophy`, `fatigue`, `resilience`, and `Overdrive` physically reshape body geometry and render `ParticleSystem` in one Scene Graph batch |
| 9 | 2026-12-04 | **Adaptive Fullscreen Stealth (`RenderMode::Stealth` vs `CornerBadge`)** | Resolves the Rage Mode vs. Resource Survival paradox: suspends rendering (`0%` GPU) during exclusive fullscreen or `gpu >= 85%` while C++ biology keeps evolving and reveals muscular aftermath on Alt-Tab |
| 10 | 2026-12-04 | **Two-Stage Survival (`Dormant` → `CellularRebirth`)** | Brief crises enter reversible `Dormant` recovery; only prolonged unrecovered zero-integrity collapse spawns Generation `N+1` with conserved inherited traits and attenuated epigenetic priors |
| 11 | 2026-12-04 | **Constrained 4-Axis `TraitProfile` + 256-Episode Memory (No Neural Nets)** | Enforces $\sum t_i \le 2.0$ metabolic trade-offs (`muscularity`, `hardiness`, `efficiency`, `sensitivity`) + EWMA Context Expectancy for genuine host specialization without ML overhead |

---

## Detailed v2 ADRs

### ADR-6: 4-Dimensional Ecological Umwelt & Habituation
- **Date:** 2026-12-04
- **Context:** Single-scalar `smoothed_pressure` forces gaming workloads and memory leaks into the same `Stressed` panic response.
- **Decision:** Decompose `HostObservation` into `threat_pressure`, `kinetic_intensity`, `nutrient_availability`, and `novelty`, with context-specific habituation offsets that apply only to steady RAM/CPU baselines—never to active page-fault thrashing, thermal throttling, or self-overhead overruns.
- **Consequences:** Requires Win32 PDH GPU/page-fault/input/fullscreen collectors in Phase E1 (`kContractVersion = 3`).

### ADR-8 & ADR-9: Procedural Scene Graph Rig & Adaptive Stealth
- **Date:** 2026-12-04
- **Context:** Static SVG skins cannot express gradual muscular growth or structural atrophy, and rendering bright Rage effects during fullscreen gaming violates [NORTHSTAR.md](file:///D:/Prometheus/NORTHSTAR.md) resource discipline.
- **Decision:** Retire static character skin swapping in Phase E3 in favour of 3 genesis anatomical archetypes (`Quadruped`, `Biped`, `SymbiontCore`) rendered via C++ `QSGGeometryNode` + batched `ParticleSystem` geometry, paired with `RenderMode::Stealth` (`gpu >= 0.85` or exclusive fullscreen) and `RenderMode::CornerBadge` (`gpu < 0.85`).
- **Consequences:** Preserves `LocomotionEngine` deterministic movement; requires custom `QQuickItem` (`OrganismBodyItem`) and removes dependency on runtime SVG swapping.

### ADR-10 & ADR-11: Constrained Trait Specialization & Cellular Rebirth
- **Date:** 2026-12-04
- **Context:** Monotonic `adaptation` in v1 always climbs to `1.0`, making every organism converge identically, while `events` in SQLite is write-only.
- **Decision:** Introduce SQLite Schema v2 (`episodes` 256-row ring buffer, `context_baselines`, `morphology_state`, `trait_profile`, `lineage_archive`), enforce a metabolic conservation cap across 4 traits, and gate `CellularRebirth` strictly behind prolonged unrecovered zero-integrity collapse.
- **Consequences:** Enables falsifiable 100-hour replay verification comparing Gaming Rig vs. Battery Laptop trait divergence.
