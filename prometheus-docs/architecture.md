# Architecture (v2 — Seven-Engine Ecological Organism)

> **Status:** **v2 Ecological Organism Implemented (`kContractVersion = 3`, SQLite Schema v2).**  
> Formal process-level benchmark comparisons (`scripts/benchmark.ps1`) remain `TBD` until archived on a documented machine.

---

## 1. Overview: Seven Independent Engines

PROMETHEUS separates artificial-life simulation from desktop presentation through seven decoupled engines orchestrated by a deterministic runtime:

```mermaid
flowchart LR
    HOST[Windows Host Telemetry] --> PERC[1. Perception Engine\nsensory/ + platform/windows/]
    SYN[Synthetic Telemetry] --> PERC
    PERC -->|HostObservation| CLASS[Ecological Classifier]
    CLASS -->|EcologicalSignals| BIO[2. Biology Engine\nbiology/ Physiology + Morphology]
    BIO -->|OrganismState| BEH[3. Behaviour Engine\nbrain/ Shield + Utility Arbiter]
    EVO[4. Evolution & Memory Cache\nmemory/ Expectancy + Traits] <--> BEH
    EVO <--> BIO
    BEH -->|Behaviour + Intent| RES[5. Resource Management Engine\nmetabolism/ + Self-Cost Guard]
    BIO --> RES
    HOST -->|Fullscreen + GPU Load| RES
    RES -->|ComputeBudget + RenderMode| BODY[6a. Embodiment Kinematics\nbody/ Rig + ParticlePool]
    BODY --> COORD[Runtime Coordinator\ncore/ SimulationThread]
    COORD -->|Immutable OrganismSnapshot| UI[6b. Qt 6 Scene Graph UI\nui/ QSGGeometryNode]
    COORD <-->|Async WAL Queue| DB[(7. Persistence Engine\nSQLite Schema v2)]
```

**Core Invariant:** **Perception observes facts → Biology integrates physiology & growth → Behaviour arbitrates drives → Resource Management caps compute & render stealth → Embodiment obeys budget.**

---

## 2. Engine Responsibilities & Dependency Boundaries

| Engine | Module Path | Responsibilities | Strictly Forbidden |
|---|---|---|---|
| **1. Perception** | `sensory/`, `platform/windows/` | Poll CPU, own-process CPU/RSS, RAM commit/page faults, GPU PDH 3D/VRAM, battery, thermal, input idle/cadence, fullscreen occlusion; stamp `steady_clock` + `valid` flags | Biological decisions, rendering, DB writes |
| **2. Biology** | `biology/` *(evolved from `brain/HomeostasisEngine`)* | Pure C++20 deterministic integration of `PhysiologyState`, slow `MorphologyState`, and derived ecological signals | Win32 APIs, Qt headers, heap allocation in hot loop |
| **3. Behaviour** | `brain/` *(evolved from `BehaviourFSM`)* | Layer 1 Hard Survival Shield + Layer 2 Utility Arbiter with hysteresis, dwell locks, and `MemoryExpectancy` bias | Polling OS handles, overriding `HardLimits` |
| **4. Evolution & Memory** | `memory/` | Online EWMA `ContextExpectancy`, `ContextBaselines` habituation, bounded `TraitProfile` adaptation, Two-Stage `CellularRebirth` lineage rules | Real-time render/frame coupling |
| **5. Resource Management** | `metabolism/` | Map `(Behaviour, Physiology, HostContention, FullscreenState, SelfCost)` → `ComputeBudget` & `RenderMode`; enforce asymmetric pacing & `HardLimits` | Visual styling, bypassing `HardLimits` |
| **6. Embodiment** | `body/` + `ui/` + `resources/qml/` | C++ `MorphologyRig` & `ParticleSystem` kinematics (`body/`); `OrganismViewModel` + batched `QSGGeometryNode` procedural rendering (`ui/`) | Reading Win32 telemetry directly, mutating simulation state |
| **7. Persistence** | `memory/` (async SQLite worker) | Atomic transactional WAL checkpoints, schema v1→v2 migration, 256-row `episodes` ring buffer, `lineage_archive` | Blocking GUI or Simulation thread hot loop |

**Compile-Time Dependency Direction:**
`app / ui → core → {sensory, biology, brain, metabolism, body, memory}`.
`biology/`, `brain/`, `metabolism/`, and `body/` depend **only** on C++20 STL + `include/prometheus/common/`.

---

## 3. Execution Loop & Threading Model

### Three Isolated Execution Domains

| Thread | Owns | Timing / Budget Rule |
|---|---|---|
| **Sensor Worker** | `RealSensorProvider` / `SyntheticProvider` | Adaptive interval (`0.5 s` active → `5.0 s` dormant/stealth); mutex-guarded latest `HostObservation` |
| **Simulation Thread** | Perception Classifier, Biology, Behaviour, Evolution Cache, Resource Management, Body Kinematics | Budget-paced `1–30 Hz` (`target_sim_hz`), dropping to `2–5 Hz` during `RenderMode::Stealth`, and parking at `0.2 Hz` heartbeat during `Dormant` |
| **Persistence Worker** | SQLite WAL connection (`MemoryManager`) | Bounded single-slot/ring queue flushed asynchronously on transitions, `CellularRebirth`, periodic `60 s` checkpoint, and clean shutdown |
| **Qt GUI / Render Thread** | `OrganismViewModel`, QML Shell, `QSGGeometryNode` | Receives `std::shared_ptr<const OrganismSnapshot>` via `Qt::QueuedConnection`; renders strictly inside `budget.target_render_hz`; halts `FrameAnimation` completely in `Dormant` or `Stealth` |

### Per-Tick Deterministic Update Order
```text
1. obs      = sensorWorker.latest()                              // steady_clock + validity flags
2. ctx      = perceptionClassifier.classify(obs, baselines)      // threat, kinetic, nutrient, novelty
3. physNext = biologyEngine.step(phys, morph, traits, budget, ctx, dt)
4. decision = behaviourArbiter.evaluate(physNext, morph, ctx, expectancy, activeEmergencies)
5. budget   = resourceManager.calculate(obs, physNext, decision, selfMetrics, dt) // clamps HardLimits
6. if (decision.episodeCompleted) evolutionEngine.recordEpisodeAndUpdateTraits(...)
7. if (cellularRebirthTriggered)  evolutionEngine.executeRebirth(state, traits, archive)
8. bodyRig.step(budget, physNext, morph, decision, dt)           // skips heavy particles in Stealth/Dormant
9. publishImmutableSnapshot() + enqueuePersistenceIfTriggered()
```

---

## 4. Compute Budget, Self-Overhead Guard & Adaptive Fullscreen Stealth

### 4.1 Quality Tiers & Render Modes

| `QualityTier` | `RenderMode` | `target_sim_hz` | `target_render_hz` | `max_particles` | Rig LOD |
|---|---|---|---|---|---|
| `Tier0_Dormant` | `DormantFrozen` | `0.2 Hz` (parked) | `0 Hz` (event-only) | `0` | Collapsed static cocoon |
| `Tier1_Critical` | `Reduced` / `Stealth` | `2–5 Hz` | `0–5 Hz` | `0–15` | Minimal polygon / hidden |
| `Tier2_Constrained` | `Reduced` / `CornerBadge` | `10–12 Hz` | `8–12 Hz` | `30–60` | Low-tessellation rig, no glow |
| `Tier3_Nominal` | `Full` | `20 Hz` | `20 Hz` | `150` | Full procedural rig + batched particles |
| `Tier4_Optimal` | `Full` | `30 Hz` | `30 Hz` | `300` | Full rig, vascular pulse, full particles |

*(All numeric values above are initial, untuned starting points.)*

### 4.2 Adaptive Fullscreen Stealth (Resolving the Rage Mode Paradox)
When `HostObservation` detects a fullscreen application (`SHQueryUserNotificationState` == `QUNS_RUNNING_D3D_FULL_SCREEN` / `QUNS_BUSY`):
- **Case A — High Contention (`gpu_3d_load >= 0.85` or `gpu_vram_pressure >= 0.85` or exclusive fullscreen):**
  `ResourceManager` immediately enforces `RenderMode::Stealth`.
  - The QML window suspends scene graph rendering, sets `target_render_hz = 0`, zeroes particle emission, and hides or yields compositor surface so **GPU overhead drops to ~0%**.
  - The **C++ Biology Engine continues running at 2–5 Hz**, experiencing `Overdrive`, draining `stamina`, accumulating `fatigue`, recording episodic memory, and growing slow `hypertrophy`.
  - On Alt-Tab or game exit, rendering resumes immediately, revealing the organism's muscular post-battle form and active cooldown.
- **Case B — Low/Moderate Load Fullscreen (`gpu_3d_load < 0.85` and spare VRAM headroom):**
  `ResourceManager` selects `RenderMode::CornerBadge` (a small, non-intrusive, low-Hz corner silhouette with zero particles, subject to user preference).

### 4.3 Self-Overhead Feedback Guard
PROMETHEUS measures its **own** process CPU% (`GetProcessTimes`) and Private Working Set (`GetProcessMemoryInfo`):
- If own CPU exceeds `kSelfCpuSoftCapPct` (e.g., `1.5%`, *initial, untuned*) or own RAM exceeds `kSelfMemorySoftCapMB` (e.g., `64 MB`), `PerceptionClassifier` injects an **internal self-overload penalty** into `threat_pressure`, and `ResourceManager` immediately caps `QualityTier` downward. The organism literally protects the host from itself.

---

## 5. Two-Stage Dormancy & Cellular Rebirth Lifecycle

1. **Stage 1 — Reversible Dormancy (`Behaviour::Dormant`):**
   - Triggered immediately by biological collapse (`integrity <= 0.15` or `energy_reserve <= 0.05`), thermal throttling, or critical battery.
   - Saves checkpoint first, halts normal simulation/particles/timers, parks `SimulationThread` on a condition variable waking at `0.2 Hz` to sample host recovery.
2. **Stage 2 — Cellular Rebirth (`Generation N + 1`):**
   - Triggered **only** if `integrity` remains pinned at `0.0` in unrecovered collapse for `kFatalCollapseDwellSeconds` (long-duration cumulative neglect, never brief stress spikes).
   - Persistence atomically writes the dying parent record to `lineage_archive`, increments `generation`, mutates/inherits `TraitProfile` + attenuated `ContextExpectancy`, resets `PhysiologyState` to juvenile defaults, and emits a clean rebirth event.

---

## 6. Persistence Architecture: SQLite Schema v2

All writes run on the Persistence Worker inside `BEGIN IMMEDIATE ... COMMIT` transactions using SQLite WAL mode (`PRAGMA journal_mode=WAL;`), with automatic migration from Schema v1 (`checkpoints`, `events`, `organism`, `schema_version`) and conservative fallback on corruption.

```sql
-- Schema v2 Target Layout
CREATE TABLE IF NOT EXISTS schema_version (
    version INTEGER NOT NULL
);

-- Single active organism lineage record
CREATE TABLE IF NOT EXISTS organism (
    id                 INTEGER PRIMARY KEY CHECK (id = 1),
    lineage_uuid       TEXT    NOT NULL,
    generation         INTEGER NOT NULL DEFAULT 1,
    archetype          INTEGER NOT NULL, -- 0: Quadruped, 1: Biped, 2: SymbiontCore
    age_seconds        REAL    NOT NULL DEFAULT 0.0,
    total_rebirths     INTEGER NOT NULL DEFAULT 0,
    created_epoch_s    INTEGER NOT NULL
);

-- Atomic fast physiology + behaviour checkpoint (replaces v1 checkpoints)
CREATE TABLE IF NOT EXISTS physiology_checkpoint (
    id                    INTEGER PRIMARY KEY CHECK (id = 1),
    timestamp_s           INTEGER NOT NULL,
    energy_reserve        REAL    NOT NULL,
    stamina               REAL    NOT NULL,
    fatigue               REAL    NOT NULL,
    arousal               REAL    NOT NULL,
    allostatic_load       REAL    NOT NULL,
    integrity             REAL    NOT NULL,
    behaviour             INTEGER NOT NULL,
    dwell_time_s          REAL    NOT NULL,
    fatal_collapse_dwell  REAL    NOT NULL
);

-- Slow continuous physical build
CREATE TABLE IF NOT EXISTS morphology_state (
    id              INTEGER PRIMARY KEY CHECK (id = 1),
    hypertrophy     REAL    NOT NULL,
    resilience      REAL    NOT NULL
);

-- Constrained 4-axis trait specialization (sum <= 2.0)
CREATE TABLE IF NOT EXISTS trait_profile (
    id              INTEGER PRIMARY KEY CHECK (id = 1),
    muscularity     REAL    NOT NULL,
    hardiness       REAL    NOT NULL,
    efficiency      REAL    NOT NULL,
    sensitivity     REAL    NOT NULL
);

-- Contextual habituation baselines & EWMA expectancies (one row per HostContext)
CREATE TABLE IF NOT EXISTS context_baselines (
    context_id        INTEGER PRIMARY KEY,
    baseline_cpu      REAL    NOT NULL,
    baseline_ram      REAL    NOT NULL,
    expectancy_ewma   REAL    NOT NULL,
    exposure_count    INTEGER NOT NULL
);

-- Bounded 256-entry episodic ring buffer (oldest overwritten when count > 256)
CREATE TABLE IF NOT EXISTS episodes (
    slot_index        INTEGER PRIMARY KEY CHECK (slot_index >= 0 AND slot_index < 256),
    timestamp_s       INTEGER NOT NULL,
    context_id        INTEGER NOT NULL,
    behaviour         INTEGER NOT NULL,
    duration_s        REAL    NOT NULL,
    avg_kinetic       REAL    NOT NULL,
    peak_threat       REAL    NOT NULL,
    energy_delta      REAL    NOT NULL,
    integrity_delta   REAL    NOT NULL,
    outcome_score     REAL    NOT NULL
);

-- Generational rebirth history (bounded archive, e.g. capped or pruned past 64 generations)
CREATE TABLE IF NOT EXISTS lineage_archive (
    generation        INTEGER PRIMARY KEY,
    ended_epoch_s     INTEGER NOT NULL,
    lifespan_s        REAL    NOT NULL,
    cause_of_death    TEXT    NOT NULL,
    final_hypertrophy REAL    NOT NULL,
    final_resilience  REAL    NOT NULL,
    muscularity       REAL    NOT NULL,
    hardiness         REAL    NOT NULL,
    efficiency        REAL    NOT NULL,
    sensitivity       REAL    NOT NULL
);

-- Bounded diagnostic transition events (pruned to last 512 rows)
CREATE TABLE IF NOT EXISTS events (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp   INTEGER NOT NULL,
    event_type  TEXT    NOT NULL,
    description TEXT
);
```
