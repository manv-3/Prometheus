#include "prometheus/memory/EvolutionEngine.hpp"
#include <algorithm>
#include <cmath>

namespace prometheus::memory {

namespace {
float clamp01(float v) noexcept {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}
} // namespace

EvolutionEngine::EvolutionEngine(const EvolutionConfig& cfg) noexcept
    : cfg_(cfg) {}

void EvolutionEngine::normalizeTraitProfile(common::TraitProfile& t) noexcept {
    constexpr float lo  = common::TraitProfile::kTraitMin;
    constexpr float hi  = common::TraitProfile::kTraitMax;
    constexpr float cap = common::TraitProfile::kTraitConservationCap;

    auto clampT = [lo, hi](float v) noexcept {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : 0.5f;
    };

    t.muscularity = clampT(t.muscularity);
    t.hardiness   = clampT(t.hardiness);
    t.efficiency  = clampT(t.efficiency);
    t.sensitivity = clampT(t.sensitivity);

    const float sum = t.muscularity + t.hardiness + t.efficiency + t.sensitivity;
    if (sum > cap) {
        // Scale excess above the minimum floor proportionally so sum == cap
        const float minFloorSum = 4.0f * lo;
        const float availAboveFloor = std::max(1e-5f, sum - minFloorSum);
        const float targetAboveFloor = std::max(0.0f, cap - minFloorSum);
        const float scale = targetAboveFloor / availAboveFloor;

        t.muscularity = std::clamp(lo + (t.muscularity - lo) * scale, lo, hi);
        t.hardiness   = std::clamp(lo + (t.hardiness - lo) * scale, lo, hi);
        t.efficiency  = std::clamp(lo + (t.efficiency - lo) * scale, lo, hi);
        t.sensitivity = std::clamp(lo + (t.sensitivity - lo) * scale, lo, hi);
    }
}

void EvolutionEngine::consolidateTraits(
    common::OrganismState& state,
    const common::EcologicalSignals& eco,
    const common::HostObservation& obs,
    float dt_seconds) const noexcept
{
    if (!std::isfinite(dt_seconds) || dt_seconds <= 0.0f) return;
    const float dt = std::min(dt_seconds, 10.0f);
    const float r  = cfg_.trait_plasticity_rate * dt;

    float dMusc = 0.0f;
    float dHard = 0.0f;
    float dEff  = 0.0f;
    float dSens = 0.0f;

    // 1. Muscularity: grows under active Overdrive / kinetic challenges
    if (state.current_behaviour == common::Behaviour::Overdrive ||
        (state.current_behaviour == common::Behaviour::Exploring && eco.kinetic_intensity > 0.45f)) {
        dMusc += r * (0.4f + 0.6f * eco.kinetic_intensity);
    }

    // 2. Hardiness: grows during Recovering from threat cycles with sound integrity
    if (state.current_behaviour == common::Behaviour::Recovering &&
        state.physiology.integrity > 0.60f &&
        state.physiology.allostatic_load > 0.15f) {
        dHard += r * 0.9f;
    }

    // 3. Efficiency: grows under battery discharge or prolonged lean energy foraging
    const bool onBattery = obs.battery.has_value() && obs.battery->is_discharging;
    if (onBattery || state.current_behaviour == common::Behaviour::Foraging ||
        (state.current_behaviour == common::Behaviour::Recovering && state.physiology.energy_reserve < 0.50f)) {
        dEff += r * (onBattery ? 1.2f : 0.7f);
    }

    // 4. Sensitivity: grows under calm user engagement and novelty tracking
    if ((state.current_behaviour == common::Behaviour::Observing ||
         state.current_behaviour == common::Behaviour::Foraging) &&
        eco.threat_pressure < 0.35f) {
        dSens += r * (0.5f + 0.5f * eco.novelty);
    }

    if (dMusc == 0.0f && dHard == 0.0f && dEff == 0.0f && dSens == 0.0f) return;

    state.traits.muscularity += dMusc;
    state.traits.hardiness   += dHard;
    state.traits.efficiency  += dEff;
    state.traits.sensitivity += dSens;
    normalizeTraitProfile(state.traits);
}

void EvolutionEngine::updateContextBaseline(
    common::ContextMemoryTable& table,
    const common::HostObservation& obs,
    float dt_seconds) const noexcept
{
    if (!std::isfinite(dt_seconds) || dt_seconds <= 0.0f) return;
    if (obs.foreground_context == common::HostContext::Unknown) return;

    // Never habituate baselines while disk/swap thrashing is active
    if (obs.page_fault_rate_norm.valid && obs.page_fault_rate_norm.value >= 0.25f) {
        return;
    }

    auto& entry = table.at(obs.foreground_context);
    const float alpha = 1.0f - std::exp(-cfg_.baseline_adapt_rate * std::min(dt_seconds, 10.0f));

    if (obs.cpu_load.valid && std::isfinite(obs.cpu_load.value)) {
        entry.baseline_cpu = clamp01(entry.baseline_cpu + alpha * (clamp01(obs.cpu_load.value) - entry.baseline_cpu));
    }
    if (obs.ram_commit_ratio.valid && std::isfinite(obs.ram_commit_ratio.value)) {
        entry.baseline_ram = clamp01(entry.baseline_ram + alpha * (clamp01(obs.ram_commit_ratio.value) - entry.baseline_ram));
    }
}

common::EpisodeSummary EvolutionEngine::finalizeEpisode(
    common::ContextMemoryTable& table,
    common::HostContext ctx,
    common::Behaviour behaviour,
    int64_t timestamp_s,
    float duration_s,
    float avg_kinetic,
    float peak_threat,
    float energy_delta,
    float integrity_delta) const noexcept
{
    common::EpisodeSummary ep{};
    ep.timestamp_s     = timestamp_s;
    ep.context         = ctx;
    ep.behaviour       = behaviour;
    ep.duration_s      = std::max(0.0f, duration_s);
    ep.avg_kinetic     = clamp01(avg_kinetic);
    ep.peak_threat     = clamp01(peak_threat);
    ep.energy_delta    = std::clamp(energy_delta, -1.0f, 1.0f);
    ep.integrity_delta = std::clamp(integrity_delta, -1.0f, 1.0f);

    // Outcome score in [-1, +1]: integrity preservation & thriving outweigh energy burn
    float score = 2.0f * ep.integrity_delta + 0.5f * ep.energy_delta;
    if (behaviour == common::Behaviour::Overdrive && ep.integrity_delta >= -0.02f) {
        score += 0.30f; // Successful sympathetic burst builds positive expectancy
    } else if (behaviour == common::Behaviour::Stressed || behaviour == common::Behaviour::Dormant) {
        score -= 0.35f;
    }
    ep.outcome_score = std::clamp(score, -1.0f, 1.0f);

    auto& entry = table.at(ctx);
    const float a = std::clamp(cfg_.expectancy_ewma_alpha, 0.05f, 1.0f);
    entry.expectancy_ewma = std::clamp(
        entry.expectancy_ewma + a * (ep.outcome_score - entry.expectancy_ewma),
        -1.0f, 1.0f);
    if (entry.exposure_count < 1000000u) {
        ++entry.exposure_count;
    }

    return ep;
}

bool EvolutionEngine::evaluateRebirth(
    common::OrganismState& state,
    common::ContextMemoryTable& table,
    int64_t epoch_s,
    float dt_seconds,
    std::optional<common::LineageArchiveRecord>& outArchive) const noexcept
{
    outArchive.reset();
    if (!std::isfinite(dt_seconds) || dt_seconds <= 0.0f) return false;

    const bool fatalCollapse =
        (state.current_behaviour == common::Behaviour::Dormant) &&
        (state.physiology.integrity <= 0.01f);

    if (!fatalCollapse) {
        state.fatal_collapse_dwell_seconds = std::max(
            0.0f, state.fatal_collapse_dwell_seconds - dt_seconds * 2.0f);
        return false;
    }

    state.fatal_collapse_dwell_seconds += dt_seconds;
    if (state.fatal_collapse_dwell_seconds < cfg_.fatal_collapse_dwell_seconds) {
        return false;
    }

    // Stage 2 Cellular Rebirth triggered!
    const bool starved = (state.physiology.energy_reserve <= 0.06f);
    common::LineageArchiveRecord rec{};
    rec.generation        = state.generation;
    rec.ended_epoch_s     = epoch_s;
    rec.lifespan_s        = state.age_seconds;
    rec.cause_of_death    = starved ? "FatalStarvation" : "FatalAllostaticCollapse";
    rec.final_hypertrophy = state.morphology.hypertrophy;
    rec.final_resilience  = state.morphology.resilience;
    rec.final_traits      = state.traits;
    outArchive = rec;

    // Inherit traits with adaptive bias against parent's cause of death
    const float w = std::clamp(cfg_.rebirth_parent_trait_weight, 0.0f, 1.0f);
    common::TraitProfile nextTraits{};
    nextTraits.muscularity = w * state.traits.muscularity + (1.0f - w) * 0.50f;
    nextTraits.hardiness   = w * state.traits.hardiness   + (1.0f - w) * 0.50f + (starved ? 0.0f : 0.10f);
    nextTraits.efficiency  = w * state.traits.efficiency  + (1.0f - w) * 0.50f + (starved ? 0.12f : 0.0f);
    nextTraits.sensitivity = w * state.traits.sensitivity + (1.0f - w) * 0.50f;
    normalizeTraitProfile(nextTraits);

    // Epigenetic retention of context expectancies (50% attenuation)
    const float epi = std::clamp(cfg_.rebirth_epigenetic_retention, 0.0f, 1.0f);
    for (auto& entry : table.entries) {
        entry.expectancy_ewma *= epi;
    }

    // Spawn Generation N + 1 juvenile organism
    state.generation += 1;
    state.total_rebirths += 1;
    state.age_seconds = 0.0;
    state.traits = nextTraits;
    state.morphology.hypertrophy = 0.15f;
    state.morphology.resilience  = std::clamp(state.morphology.resilience * 0.25f, 0.05f, 0.40f);
    state.physiology = common::PhysiologyState{};
    state.current_behaviour = common::Behaviour::Recovering;
    state.dwell_time_seconds = 0.0f;
    state.fatal_collapse_dwell_seconds = 0.0f;

    return true;
}

} // namespace prometheus::memory
