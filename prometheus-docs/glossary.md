# Glossary

| Term | Meaning in PROMETHEUS |
|---|---|
| **Adaptive Fullscreen Stealth** | Resource-protection policy selecting `RenderMode::Stealth` (0% render/GPU cost) during exclusive fullscreen or `gpu >= 85%`, and `RenderMode::CornerBadge` when GPU headroom allows, while C++ biology continues simulating |
| **Allostatic load** | Harmful physiological strain (`[0, 1]`) caused by unresolved host contention, thermal danger, starvation, or overwork; orthogonal to `arousal` |
| **Arousal** | Autonomic sympathetic activation (`[0, 1]`); paired with low `allostatic_load` and high `stamina` it fuels `Overdrive` (Rage Mode), whereas paired with high threat it produces `Stressed` panic |
| **BodyArchetype** | Genesis structural body plan (`Quadruped`, `Biped`, `SymbiontCore`) deformed procedurally by `MorphologyParams` |
| **Behaviour** | Selected organism mode (`Dormant`, `Stressed`, `Recovering`, `Foraging`, `Idle`, `Observing`, `Exploring`, `Overdrive`) |
| **Cellular rebirth** | Stage 2 lineage survival mechanism: triggered only after prolonged unrecovered zero-integrity collapse, archiving the parent and spawning Generation `N+1` with inherited traits and attenuated epigenetic priors |
| **Compute budget** | Explicit hard-clamped execution caps (`QualityTier`, `RenderMode`, sim/render Hz, particle cap, rig LOD) |
| **Context expectancy** | EWMA score cached per `HostContext` from recent episodic outcomes, biasing the Behaviour Arbiter via anticipatory allostasis |
| **Decorative biology** | An internal variable with no causal effect or test; prohibited by [NORTHSTAR.md](file:///D:/Prometheus/NORTHSTAR.md) |
| **Dormancy** | Stage 1 reversible cryptobiosis (`Dormant` / `DormantFrozen`): stops normal simulation, renders, and timers, parking at a `0.2 Hz` recovery heartbeat while preserving identity |
| **Dwell time** | Minimum elapsed time in a behaviour before voluntary transitions are permitted |
| **Ecological umwelt** | The 4D interpreted sensory environment (`threat_pressure`, `kinetic_intensity`, `nutrient_availability`, `novelty`) replacing 1D scalar pressure |
| **EMA** | Exponential moving average used to smooth noisy telemetry with asymmetric rise/fall time constants |
| **Epigenetic prior** | Attenuated parent `ContextExpectancy` carried across `CellularRebirth` into Generation `N+1` |
| **Fatigue** | Accumulated metabolic wear (`[0, 1]`) that caps maximum achievable `stamina` and clears only during `Recovering` or `Dormant` |
| **Foraging** | Autonomous trophic mode that harvests safe host headroom and calm interaction entropy to rebuild `energy_reserve` |
| **Habituation** | Context-specific adaptation of steady CPU/RAM baselines so routine non-thrashing workloads cease triggering false stress |
| **Hard limits** | Unconditional safety caps (`ComputeBudget::HARD_*`) enforced last; never overridden by Brain, Evolution, or UI |
| **Hormesis** | Strengthening of `resilience` earned by surviving and recovering from moderate threat cycles without losing `integrity` |
| **Host observation** | Timestamped (`steady_clock`), validity-flagged (`Metric<T>`) hardware & desktop activity sample |
| **Hypertrophy** | Slow muscular/structural development (`[0, 1]`) earned through healthy exertion (`Overdrive`/`Exploring`), increasing stamina efficiency and procedural rig mass |
| **Metabolic trait budget** | Conservation constraint ($\sum t_i \le 2.0$) forcing trade-offs among `muscularity`, `hardiness`, `efficiency`, and `sensitivity` |
| **MorphologyParams** | Continuous structural rig values (`torso_mass`, `shoulder_flare`, `spine_hunch`, `ridge_extension`, `armour_density`, `eye_slant`, etc.) consumed by `QSGGeometryNode` |
| **Overdrive (Rage Mode)** | High-arousal sympathetic surge entered during energetic host activity (`kinetic_intensity`) when internal readiness (`energy_reserve`, `stamina`, `integrity`) permits |
| **Private working set** | Resident RAM attributable solely to the PROMETHEUS process, monitored by the Self-Overhead Guard |
| **Quality tier** | Discrete compute tier `0` (`Tier0_Dormant`) through `4` (`Tier4_Optimal`) |
| **Snapshot** | Immutable `OrganismSnapshot` published per simulation tick to the GUI thread |
| **Stamina** | Acute burst exertion reserve (`[0, 1]`), refilled from `energy_reserve` up to a ceiling capped by `fatigue` |
| **Synthetic telemetry** | Deterministic scripted observation curves (`--synthetic`) used for unit tests, replay verification, and demos |
