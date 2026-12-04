# Organism Model (v2 — Ecological Artificial Life)

> **Status:** **Design Specification (v2 Redesign)** — Target model for the next evolution of PROMETHEUS.  
> For the currently implemented v1 baseline in `src/brain/`, see `HomeostasisEngine.hpp` / `BehaviourFSM.hpp` (`kContractVersion = 2`).  
> **Rule of Honesty ([NORTHSTAR.md](../NORTHSTAR.md)):** Every parameter below marked *(initial, untuned)* must be calibrated via deterministic replay and process benchmarks. Every internal variable has an explicit causal effect and falsifiable test.

---

## 1. Core Shift: From 1D Pressure Gauge to Ecological Organism

In the v1 baseline, host signals were collapsed into one scalar `smoothed_pressure ∈ [0, 1]`, and `OrganismState` tracked five drives (`energy`, `health`, `stress`, `curiosity`, `adaptation`). That design proved bounded resource survival, but left two fundamental gaps:
1. The organism could not distinguish **toxic contention** (RAM thrashing, thermal throttling) from **high-energy symbiotic play** (an active 3D game on a cool, well-supplied host).
2. Internal biology lacked exertion limits (`stamina` vs. `fatigue`), physical growth (`hypertrophy`), and memory-driven adaptation.

The v2 model separates **Ecological Perception (4D Umwelt)**, **Fast Physiology** (seconds–minutes), **Slow Morphology** (hours–weeks), **Allostatic Behaviour**, and **Constrained Trait Evolution**.

---

## 2. The 4-Dimensional Ecological Umwelt

Instead of collapsing telemetry to one number, the Perception Classifier decomposes valid host observations into four orthogonal signals in `[0.0, 1.0]` (never treating `valid=false` as `0.0`; weights renormalize over the valid set):

| Signal | Symbol | Primary Inputs | Biological Meaning |
|---|---|---|---|
| **Threat Pressure** | $P_{\text{threat}}$ | RAM commit + page-fault delta, thermal headroom / throttling, critical battery, severe CPU starvation (discounted when healthy `HighIntensity3D`), **own-process budget overrun** | Host contention or danger that threatens organism survival |
| **Kinetic Intensity** | $I_{\text{kinetic}}$ | GPU 3D/Compute engine load, foreground `HighIntensity3D` context, user input burst cadence, attenuated when $P_{\text{threat}}$ is high | High-throughput energetic environment (e.g. gaming, active 3D/media creation) |
| **Nutrient Availability** | $N_{\text{avail}}$ | $(1 - P_{\text{threat}}) \times \text{power\_factor} \times (\text{headroom} + \text{calm\_interaction\_flux})$ | Safe compute headroom and interaction entropy harvestable as fuel |
| **Novelty** | $\Delta_{\text{nov}}$ | $|\text{EMA}_{\text{fast}}(S) - \text{EMA}_{\text{slow}}(S)|$ + context-category transitions | Surprise relative to the organism's learned baseline |

### Habituation & Context Baselines
- Each coarse context category (`DesktopIdle`, `Productivity`, `MediaPlayback`, `HighIntensity3D`) maintains a bounded rolling baseline `(baseline_cpu, baseline_ram)`.
- Steady memory allocation (e.g., an IDE consistently holding 55% RAM with minimal page faults) shifts the context's `habituation_offset` upward so it stops generating false `threat_pressure`.
- **Safety invariant:** Active page-fault thrashing, thermal throttling, critical battery, and own-process overrun **never habituate**.

---

## 3. Biological Variables & Causal Equations

All continuous variables are strictly clamped to `[0.0, 1.0]` and integrated using deterministic bounded sub-stepping (`max_substep = 0.25 s`, `max_total_dt = 30.0 s`, *initial, untuned*).

### 3.1 Fast Physiology (`PhysiologyState`, seconds to minutes)

| Variable | Symbol | Range | Causal Role | Falsifiable Test |
|---|---|---|---|---|
| **Energy Reserve** | $E$ | `[0, 1]` | Long-term caloric store; fuels healing, stamina refill, and active computation (`c_tier`); low $E$ drives `Foraging` / `Dormant` | Scales inversely with `QualityTier`; critical low triggers `Dormant` |
| **Stamina** | $St$ | `[0, 1]` | Short-term burst buffer spent during `Overdrive` / `Exploring`; refills from $E$; exhaustion forces cooldown | Drops during `Overdrive` even while $E > 0.5$; forces exit to `Recovering` |
| **Fatigue** | $F$ | `[0, 1]` | Accumulated metabolic wear; caps max stamina ($St_{\max} = 1 - 0.65 F$); clears **only** during `Recovering` / `Dormant` | Monotonically caps `St` ceiling; persists across brief pauses until true rest |
| **Arousal** | $A$ | `[0, 1]` | Sympathetic activation distinct from stress (Affect Circumplex); drives `Overdrive` when $P_{\text{threat}}$ is low, or `Stressed` panic when high | High $I_{\text{kinetic}}$ + low $P_{\text{threat}}$ elevates $A$ without spiking $L$ |
| **Allostatic Load** | $L$ | `[0, 1]` | Physiological stress from unresolved threat, starvation, or forced overwork; damages `integrity` above critical threshold | Rises under RAM/thermal threat; dampened by `resilience` + `hardiness` |
| **Integrity** | $I$ | `[0, 1]` | Structural health; damaged by critical $L$ or starvation; repairs when safe (spending $E$); caps max `QualityTier` | Prolonged critical $L$ degrades $I$ and caps `ComputeBudget`; $I \le \theta_{\text{crit}}$ forces `Dormant` |

#### Derived Signals (No Redundant State Variables)
- **Hunger:** $H = \text{clamp}\left(1 - \frac{E}{0.70}, 0, 1\right)$ (governs `Foraging` utility and suppresses anabolic growth).
- **Internal Stability:** $S_{\text{stab}} = \text{clamp}\left(I \cdot (1 - L) \cdot (1 - 0.5 |dL/dt|_{\text{ema}}), 0, 1\right)$ (controls posture steadiness and ocular clarity).
- **Recovery Rate:** Emergent net rates $\frac{dI}{dt}, -\frac{dF}{dt}, \frac{dE}{dt}$ during `Recovering`.

#### Illustrative Sub-step Equations *(initial, untuned)*

Let $c_{\text{tier}} \in [0.05, 1.0]$ be the normalized compute cost of the active `ComputeBudget`, and $T = \{\text{muscularity}, \text{hardiness}, \text{efficiency}, \text{sensitivity}\}$ be the organism's evolved `TraitProfile`.

1. **Energy Reserve ($E$):**
   $$\frac{dE}{dt} = G_{\text{trophic}}(B, N_{\text{avail}}, T_{\text{sens}}) - \left[ k_{\text{basal}}(1 + 0.35 T_{\text{musc}} - 0.30 T_{\text{eff}}) + k_{\text{tier}} c_{\text{tier}} + k_{\text{act}}(B) + k_{\text{heal}} R_{\text{heal}} \right]$$
   Where $G_{\text{trophic}}$ is highest in `Foraging` and `Recovering` (proportional to $N_{\text{avail}}$) and zero in `Overdrive` / `Stressed`.

2. **Stamina ($St$) & Fatigue ($F$):**
   $$St_{\max} = \text{clamp}(1.0 - 0.65 F, \; 0.15, \; 1.0)$$
   $$\frac{dSt}{dt} = r_{\text{refill}}(B, E)(St_{\max} - St) - \frac{r_{\text{burn}}(B, A)}{1.0 + 0.35 M_{\text{hyp}} + 0.25 T_{\text{musc}}}$$
   $$\frac{dF}{dt} = r_{F,\text{build}}(B, A, L) - r_{F,\text{clear}}(B, N_{\text{avail}})$$
   Where $r_{F,\text{clear}} > 0$ primarily in `Recovering` and `Dormant`.

3. **Arousal ($A$) & Allostatic Load ($L$):**
   $$A_{\text{target}} = \text{clamp}(0.75 I_{\text{kinetic}} + 0.35 P_{\text{threat}} + 0.30 \Delta_{\text{nov}} - 0.30 F, \; 0, \; 1)$$
   $$L_{\text{target}} = \text{clamp}\left((P_{\text{threat}} + w_{\text{starve}} H_{\text{crit}} + w_{\text{overwork}} \max(0, F - 0.75)\,\mathbb{I}_{\text{active}}) \cdot (1 - 0.30 R_{\text{res}} - 0.25 T_{\text{hard}}), \; 0, \; 1\right)$$
   Both relax exponentially toward their targets with asymmetric rates (`k_up > k_down`).

4. **Integrity ($I$):**
   $$\frac{dI}{dt} = R_{\text{heal}}(E, L, B) - \left[k_{\text{dmg},L} \max\left(0, \frac{L - \theta_{L,\text{dmg}}}{1 - \theta_{L,\text{dmg}}}\right) + k_{\text{dmg},E} \max\left(0, \frac{\theta_{E,\text{starve}} - E}{\theta_{E,\text{starve}}}\right)\right]$$

---

### 3.2 Slow Morphology (`MorphologyState`, hours to weeks)

| Variable | Symbol | Range | Causal Role | Falsifiable Test |
|---|---|---|---|---|
| **Hypertrophy** | $M_{\text{hyp}}$ | `[0, 1]` | Muscular/structural build. Grows slowly during healthy exertion (`Overdrive`/`Exploring` with $E > 0.45, I > 0.60, L < 0.65$); atrophies under prolonged starvation/inactivity | Increases `St` efficiency; directly widens procedural rig thorax, plates, and limbs |
| **Resilience** | $R_{\text{res}}$ | `[0, 1]` | Stress hardiness earned via **hormesis** (recovering from moderate threat cycles without losing $I$); erodes after severe integrity crashes | Dampens $L_{\text{target}}$; thickens procedural outer carapace |

---

## 4. Internal States & Two-Layer Transition Policy

PROMETHEUS transitions through eight explicit `Behaviour` modes governed by a **Two-Layer Control Architecture**:

### Layer 1: Hard Survival Safety Shield (Immediate, Bypasses Dwell)
- **`Dormant`:** Entered immediately when $I \le \theta_{I,\text{dorm}}$ (`0.15`), $E \le \theta_{E,\text{dorm}}$ (`0.05`), active thermal throttling, or critical battery discharge. Stops normal simulation and rendering (`0.2 Hz` heartbeat). Exits only after hysteresis recovery on threat, $E$, and $I$.
- **`Stressed`:** Entered immediately when $L \ge \theta_{L,\text{stress}}$ (`0.72`) or fresh $P_{\text{threat}} \ge \theta_{P,\text{stress}}$ (`0.75`). Immediately drops `ComputeBudget` to `Tier1_Critical`.

### Layer 2: Allostatic Utility Arbiter (Hysteresis + Dwell Locks)
When safe from emergencies, non-emergency behaviours compete by bounded utility $U_b \in [0, 1]$ plus a **Commitment Hysteresis Bonus** ($\delta_{\text{stay}} = 0.15$ added to the current behaviour) and **Minimum Dwell Time** ($\ge 5\text{ s}$):

| Behaviour | Primary Utility Drivers | Causal Physical & Budget Effects | Natural Exit |
|---|---|---|---|
| **`Overdrive` (Rage)** | High $I_{\text{kinetic}}$ + high $A$ + readiness gates ($E > 0.35, St > 0.30, F < 0.70, I > 0.50, L < 0.60$) + positive `MemoryExpectancy` | Activates Apex stance, sharp dorsal ridges, intense ocular/vascular plasma glow; burns $St$, grows $M_{\text{hyp}}$; respects **Adaptive Fullscreen Stealth** when GPU saturated | Exits automatically to `Recovering` when $St$ exhausts ($< 0.12$) or $F > 0.80$, or to `Stressed` if threat spikes |
| **`Recovering`** | High $F$, depleted $St$, or $I < 0.85$ when $P_{\text{threat}}$ is moderate/low | Deep rhythmic breathing, tucked posture; rapidly clears $F$, repairs $I$, consolidates `hypertrophy` & `resilience` | Returns to `Idle` / `Foraging` once $F < 0.25$, $St > 0.70$, and $I$ stabilized |
| **`Foraging`** | Elevated Hunger $H$ + high $N_{\text{avail}}$ | Calm desktop grazing / gentle particle sweep; maximizes $G_{\text{trophic}}$ fuel harvest | Exits when satiated ($E > 0.85$) or $N_{\text{avail}}$ drops |
| **`Observing`** | User input burst cadence or high $\Delta_{\text{nov}}$ | Gaze orientation toward pointer/focus, dilated pupils, upright crest | Decays to `Idle` when novelty and interaction settle |
| **`Exploring`** | High $E$, low $L$, high curiosity/novelty, abundant headroom (`Tier 4`) | Lively desktop patrol, active particle arcs, modest $M_{\text{hyp}}$ maintenance | De-escalates to `Idle` / `Recovering` on load or stamina drop |
| **`Idle`** | Baseline equilibrium attractor when no urgent drive dominates | Gentle idle micro-postures, low basal upkeep | Yields to whichever drive crosses commitment margin |

---

## 5. How Rage Mode (`Overdrive`) Works Internally

Rage Mode is **not** a cosmetic trigger bound to a game `.exe` list. It is a **whole-system physiological event**:

1. **Ecological Differentiation:** Launching a game spikes `gpu_3d_load`, sets `HighIntensity3D` context, and increases user input cadence while RAM page faults and thermals stay healthy. Thus $I_{\text{kinetic}}$ surges while $P_{\text{threat}}$ stays low/moderate.
2. **Biological Gate:** High $I_{\text{kinetic}}$ elevates `arousal` ($A$) without spiking `allostatic_load` ($L$). Only if the organism has fuel ($E$), acute stamina ($St$), low fatigue ($F$), and solid integrity ($I$) does the Utility Arbiter select `Overdrive`. If the organism is already starving or fatigued, the *exact same game* pushes it into `Recovering`, `Stressed`, or `Dormant`.
3. **Exertion Cycle & Hypertrophy:** While in `Overdrive`, `stamina` drains rapidly, `fatigue` climbs, and `hypertrophy` ticks gently upward. Eventually `stamina` depletes, forcing a believable **cooldown transition into `Recovering`**—even mid-game.
4. **Adaptive Fullscreen Stealth:** If the game runs fullscreen-exclusive or pushes GPU $\ge 85\%$, `Metabolism` switches embodiment to `RenderMode::Stealth` (0% render/GPU cost) while the C++ biology continues simulating at low Hz (2–5 Hz). When the user Alt-Tabs or exits, the organism immediately renders in its newly hypertrophied, post-exertion cooldown state.

---

## 6. Continuous Morphological Archetypes

At genesis, the organism initializes one of three **Base Anatomical Archetypes** (`BodyArchetype`), each built from parametric procedural segments that deform continuously with `(hypertrophy, energy_reserve, fatigue, allostatic_load, arousal, resilience, integrity)`:

1. **`Quadruped`:** Low-slung cyber-feline/hound chassis with articulated shoulder/haunch plates, dorsal spine ridge, tail counterbalance, and forward-canting head.
2. **`Biped`:** Upright sentinel form with broadening deltoid/thorax plates, grounded stride legs, articulated arms/claws, and expressive visor-eye rig.
3. **`SymbiontCore`:** Bio-mechanical floating core surrounded by orbiting structural shields/tendrils that flare outward into aggressive spikes during `Overdrive` or lock tightly into an armoured sphere under `Stressed`/`Dormant`.

| Biological Condition | Procedural Morphological Expression (Applied Across All Archetypes) |
|---|---|
| **High `hypertrophy`** | Wider shoulder/thorax mass, thicker limb cross-sections, taller dorsal crests/plates |
| **Low `energy_reserve` (Starved)** | Narrowed torso volume, dimmed core pulse, slower ocular blink rate |
| **High `fatigue`** | Spine slump / lower center of gravity, drooped appendages, half-lidded eyes |
| **High `arousal` (`Overdrive`)** | Forward predatory crouch, extruded/sharpened energy ridges, narrowed glowing eyes, rapid core pulse |
| **High `allostatic_load` (`Stressed`)** | Inward defensive retraction, trembling micro-jitter, crimson-amber vascular warning |
| **High `resilience`** | Thicker outer armour plating, darker calloused edge accents, high stance stability |
| **`Dormant`** | Compact folded cocoon, desaturated ash palette, sealed eyes, motionless |

---

## 7. Memory, Adaptation & Constrained Evolution

### 7.1 Episodic Context Memory & Expectancy
- Significant regime completions (`Overdrive`, `Stressed`, `Dormant`, `Exploring`) append a compact summary to a bounded **256-entry SQLite ring buffer**: `(context, duration_s, avg_kinetic, peak_threat, energy_delta, integrity_delta, outcome_score)`.
- An in-memory EWMA **Context Expectancy** map caches historical outcomes per `HostContext`. If past sessions under a heavy workload consistently damaged `integrity`, the Utility Arbiter applies a preemptive negative expectancy bias against `Overdrive`/`Exploring` and prepares defensive posture early (**anticipatory allostasis**).

### 7.2 Constrained Trait Specialization (`TraitProfile`)
Long-term lifetime development updates four plastic traits, **strictly bounded by a metabolic conservation cap**:
$$\sum_{i=1}^{4} t_i \le C_{\text{budget}} \quad (t_i \in [0.10, 0.90], \; C_{\text{budget}} = 2.0, \; \text{initial baseline } t_i = 0.50)$$

When selective pressure strengthens one trait, the excess above $C_{\text{budget}}$ is normalized proportionally from the remaining traits—preventing stat inflation and forcing real ecological specialization:

| Trait | Selective Pressure | Advantage | Trade-Off Cost |
|---|---|---|---|
| **`muscularity`** | Repeated healthy `Overdrive` & exertion | Higher `hypertrophy` growth rate, greater `stamina` efficiency | Higher awake basal `energy_reserve` burn |
| **`hardiness`** | Surviving threat waves with zero `integrity` loss | Cuts `allostatic_load` gain & tissue damage | Slightly dampens `curiosity` & sensory sensitivity |
| **`efficiency`** | Extended low-power / scarce-nutrient survival | Cuts basal `energy_reserve` burn, delays `Dormant` collapse | Caps peak `Overdrive` burst intensity |
| **`sensitivity`** | Frequent calm user interaction & novelty exploration | Faster `Foraging` harvest & sharper novelty detection | Amplifies acute `allostatic_load` shock from sudden threats |

### 7.3 Two-Stage Collapse & Cellular Rebirth (Lineage)
1. **Stage 1 — Reversible Dormancy:** Hitting critical collapse ($I \le 0.15$ or $E \le 0.05$) always enters reversible `Dormant` recovery first. Normal temporary host overload never kills the organism.
2. **Stage 2 — Cellular Rebirth (`Generation N + 1`):** Only if the organism remains trapped at **zero integrity ($I == 0.0$) under unrecovered fatal collapse** beyond `kFatalCollapseDwellSeconds` (e.g., prolonged extreme host starvation/neglect, *initial, untuned* e.g. 6 hours cumulative fatal deficit), **Cellular Rebirth** triggers:
   - Archives the dying organism's final stats, age, cause of collapse, and `TraitProfile` into `lineage_archive`.
   - Increments `generation += 1` (preserving the lineage ID).
   - Seeds the offspring's `TraitProfile` via **inherited retention + bounded directional mutation** (retaining 60% of parent traits, nudging +0.08 toward the trait that would have mitigated the fatal collapse cause, re-normalized to $C_{\text{budget}}$).
   - Retains **epigenetic priors** (parent's `ContextExpectancy` weights attenuated by 50%) while resetting fast `PhysiologyState` to healthy juvenile baselines and `hypertrophy` to `0.15`.
