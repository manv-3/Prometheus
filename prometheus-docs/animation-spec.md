# Procedural Embodiment & Animation Specification

> **Status:**
> - **Implemented Baseline (Phases 1–5):** Mate-Engine-inspired QML `AnimationLayer.qml`, static character SVGs (`CharacterPanel.qml`), and C++ `LocomotionEngine` (see §9 below).
> - **Target v2 Redesign (Phase E3 Spec):** Replaces static SVG character skins and QML `Repeater` dot orbits with a **Qt 6 Scene Graph (`QSGGeometryNode`) Parametric Body Rig** driven continuously by `MorphologyParams`, `ParticleSystem`, and `RenderMode` (including **Adaptive Fullscreen Stealth**).

---

## 1. Core Principle: Body as Continuous Biological History

Static SVG skins (`cat`, `owl`, `fox`, `bot`, `slime`) decouple appearance from long-term biology. In the v2 Embodiment Engine:
1. The organism selects one **Base Anatomical Archetype** (`BodyArchetype`) at genesis: **`Quadruped`**, **`Biped`**, or **`SymbiontCore`**.
2. It **never swaps cosmetic skins at runtime**. Every visible change—muscle mass, armour plating, spine slump, dorsal spines, eye slit/dilation, core glow, and movement tension—is computed procedurally from `MorphologyParams` + `PhysiologyState` + `Behaviour`.
3. Every visual feature obeys `ComputeBudget` (`RenderMode`, `rig_tessellation_lod`, `max_particles`, `target_render_hz`).

---

## 2. Genesis Anatomical Archetypes & Procedural Rig Layers

Each archetype is assembled from five coupled procedural layers rendered inside a custom C++ `QQuickItem` (`OrganismBodyItem` using `QSGGeometryNode`):

| Layer | `Quadruped` | `Biped` | `SymbiontCore` | Driven By (`MorphologyParams`) |
|---|---|---|---|---|
| **1. Core / Thorax** | Articulated ribcage/torso spline | Broadening chest/torso hull | Central multi-ring plasma nucleus | `torso_mass`, `core_pulse_hz` |
| **2. Shoulders & Carapace** | Muscular forelimb shoulders + haunch plates | Deltoid/collar armour plates | Orbiting segmented carapace shields | `shoulder_flare`, `armour_density` |
| **3. Appendages / Limbs** | 4-point articulated stride legs + counterbalance tail | Dual legs + clawed/articulated arms | Procedural harmonic tendrils / fins | `torso_mass`, `walkPhase`, `spine_hunch` |
| **4. Dorsal Ridges / Crest** | Neck mane / spine spikes | Shoulder/brow energy crests | Radial corona spikes / vents | `ridge_extension`, `arousal` |
| **5. Ocular Rig** | Dual predatory/curious eyes + brow slant | Visor eyes + dynamic slit aperture | Central mono-iris + focus ring | `eye_dilation`, `eye_slant`, gaze vector |

---

## 3. Continuous Morphological & Behavioural Mapping

| Condition | Procedural Deformation & Visual Response |
|---|---|
| **`hypertrophy` grows** | Expands `torso_mass` and `shoulder_flare`, thickens limb capsules, sharpens silhouette angles—persists across sessions so a veteran organism visibly towers over a newborn |
| **`energy_reserve` low (Starving)** | Narrows core volume (`torso_mass` shrinks toward `0.30`), dims core luminosity, slows blink & breathing rate |
| **`fatigue` high** | Shifts `spine_hunch` negative (slumped center of gravity), lowers appendage lift, half-closes `eye_slant`, slows `LocomotionEngine` cadence |
| **`resilience` high (Hormesis)** | Increases `armour_density` (distinct segmented shell border), darkens chitinous edge tint, damps startled flinch amplitude |
| **`Overdrive` (Rage Mode)** | Positive predatory `spine_hunch`, max `shoulder_flare`, sharp extruded `ridge_extension`, narrowed fierce `eye_slant`, high-frequency `core_pulse_hz`, rapid inward/outward particle shock arcs |
| **`Stressed` (Threatened)** | Defensive inward retraction (`shoulder_flare` pulls tight), high-frequency `tremor_amp` micro-jitter, crimson-amber vascular edge flash |
| **`Observing` / `Foraging`** | Dilated `eye_dilation`, subtle `gazeLean` toward cursor/activity, gentle exploratory sway |
| **`Dormant`** | `desaturation = 1.0`, retracted cocoon silhouette, sealed eyes, `0` particles, all `FrameAnimation` drivers halted |

---

## 4. Batched Particle Rendering (Fixing the v1 Particle Disconnect)

In the v1 baseline, `src/body/ParticleSystem.cpp` updates up to 1,000 `Particle` positions/velocities in C++, while `Main.qml` ignores those coordinates and draws 12 QML `Rectangle`s.

In v2:
- `OrganismBodyItem::updatePaintNode()` renders active `ParticleSystem` slots `[0, activeCount())` via a **single batched `QSGGeometryNode`** (indexed triangle quads / point sprites) directly from the latest `OrganismSnapshot` particle buffer.
- **Cost benefit:** 1 Scene Graph draw call for 300 particles consumes substantially less CPU and QML object memory than 12 separate QML `Item` delegates, while allowing behaviour-specific particle physics (`Foraging` ambient drift, `Overdrive` vortex/shock arcs, `Stressed` erratic sparks).

---

## 5. Adaptive Fullscreen Stealth & Render LOD (`RenderMode`)

`Metabolism` (`ResourceManager`) pairs `QualityTier` with `RenderMode` to resolve the gaming vs. resource-survival paradox:

| `RenderMode` | Trigger Condition | Visual & CPU/GPU Behaviour |
|---|---|---|
| **`Full`** (`Tier 3–4`) | Desktop visible, host healthy | Smooth spline tessellation (`lod = 2`), vascular core pulse, full budgeted `ParticleSystem` draw, `20–30 Hz` |
| **`Reduced`** (`Tier 1–2`) | Moderate/high host contention | Coarse polygon rig (`lod = 1` or `0`), vascular shader off, `0–60` particles, `5–12 Hz` |
| **`CornerBadge`** | Fullscreen window active AND `gpu_3d_load < 0.85` and spare VRAM | Shrinks to unobtrusive minimal corner silhouette (`lod = 0`, `0` particles, `2–5 Hz`, no patrol locomotion) |
| **`Stealth`** | Exclusive fullscreen (`QUNS_RUNNING_D3D_FULL_SCREEN`) OR (`is_fullscreen_any && gpu_3d_load >= 0.85`) OR `vram_pressure >= 0.85` | **Zero-Contention Render Suspend:** `target_render_hz = 0`, all QML animations & Scene Graph updates halted, window yields compositor surface (**~0% GPU overhead**). C++ Biology continues at `2–5 Hz`! |
| **`DormantFrozen`** | `Behaviour::Dormant` | Cached static collapsed cocoon (`lod = 0`), greyscale, `target_render_hz = 0`, zero timers |

**Post-Game Emergence Animation:** The instant fullscreen occlusion ends (`Stealth → Full`/`Reduced`), the UI renders the organism's updated `MorphologyParams` immediately—e.g. visibly wider shoulders from newly accumulated `hypertrophy` and a rhythmic deep-breathing `Recovering` cooldown pulse as `arousal` and `stamina` stabilize.

---

## 6. Retaining & Coupling `LocomotionEngine`

The deterministic C++20 `LocomotionEngine` (`src/ui/LocomotionEngine.cpp`) remains core to physical desktop presence, updated with v2 biological coupling:
- **Gait & Patrols:** `Foraging` uses calm steady pacing; `Exploring` uses energetic strides; `Overdrive` (when on visible desktop) uses heavy, low-stance prowling; `Stressed` / `Recovering` / `Dormant` / `CornerBadge` / `Stealth` suppress autonomous walking.
- **Fatigue & Mass Coupling:** Stride frequency scales inversely with `fatigue` and `torso_mass`, while stride bounce amplitude and landing squash scale with `hypertrophy`.
- **Preserved Interactions:** Velocity-reactive drag spring sway (`swayRotation`), cursor gaze tracking (`gazeLean` / `gazeShiftX`), monitor-edge peek (`edgePeekSide`), and taskbar-edge sitting (`isSitting`).

---

## 7. Target v2 Rendering Files (Planned for Phase E3)

- `include/prometheus/body/MorphologyRig.hpp` / `src/body/MorphologyRig.cpp` — pure C++20 procedural rig vertex & spline generator (`Quadruped`, `Biped`, `SymbiontCore`)
- `include/prometheus/ui/OrganismBodyItem.hpp` / `src/ui/OrganismBodyItem.cpp` — `QQuickItem` + `QSGGeometryNode` batched body + particle renderer
- `resources/qml/Main.qml` — updated transparent host window supporting `RenderMode::Stealth` suspension, `CornerBadge` layout, and Diagnostics overlay

---

## 8. NORTHSTAR Compliance (v2 Embodiment)

| Rule | Guarantee |
|---|---|
| **No decorative morphology** | Every rig parameter (`torso_mass`, `shoulder_flare`, `ridge_extension`, `eye_slant`, etc.) maps 1:1 to causal `BiologyEngine` state |
| **Bounded geometry** | Fixed maximum vertex/index capacities per `rig_tessellation_lod` and fixed `HARD_MAX_PARTICLES` (`1000`); zero per-frame heap growth |
| **Zero-Contention Gaming** | `RenderMode::Stealth` guarantees 0 Hz rendering and zero particles under saturated fullscreen 3D loads |
| **Dormancy respected** | All `FrameAnimation` loops, locomotion ticks, and GPU passes halt cleanly in `DormantFrozen` |

---

## 9. Implemented Baseline Reference (Phases 1–5 Legacy Prototype)

*The current compiled repository (`src/ui/`, `resources/qml/`) uses a transitional Mate-Engine-inspired QML layer prior to Phase E3:*
- **`animState` & `animPulse` (`OrganismViewModel`):** Maps `Behaviour × QualityTier` to 9 string states (`"dormant"`, `"rest_deep"`, `"rest_light"`, `"idle"`, `"alert"`, `"explore_full"`, `"explore_lite"`, `"stressed_critical"`, `"stressed_mild"`) and converts upward `smoothed_pressure` spikes into a `[0, 1]` scale flinch.
- **`AnimationLayer.qml`:** Applies crossfaded `targetScale`, `targetRotation`, `targetYOffset`, stress micro-jitter, exploration dance pulse, and randomized idle micro-cycles onto `catBody`.
- **`CharacterPanel.qml` (`[C]`):** Provides 5 static SVGs (`cat`, `owl`, `fox`, `bot`, `slime`) and local file drop persisted in `QSettings` (`ui/characterId`). *(To be retired/superseded by genesis `BodyArchetype` procedural rendering in Phase E3.)*
- **`LocomotionEngine` (`[M]`):** Implemented deterministic C++20 desktop patrol, 2.6 Hz damped spring drag sway, monitor edge-peek (`±14°`), taskbar sitting, and cursor gaze, throttled by `targetRenderHz` and gated by `vm.dormant`.
