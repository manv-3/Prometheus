#include "gtest/gtest.h"
#include "prometheus/biology/BiologyEngine.hpp"
#include <cmath>
#include <limits>

using prometheus::biology::BiologyEngine;
using prometheus::common::Behaviour;
using prometheus::common::ComputeBudget;
using prometheus::common::EcologicalSignals;
using prometheus::common::OrganismState;
using prometheus::common::QualityTier;

TEST(BiologyEngineTest, SanitizesNonFiniteInputsAndMaintainsUnitBounds) {
    BiologyEngine bio;
    OrganismState s;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    s.physiology.energy_reserve  = nan;
    s.physiology.stamina         = inf;
    s.physiology.fatigue         = -inf;
    s.physiology.arousal         = nan;
    s.physiology.allostatic_load = nan;
    s.physiology.integrity       = -1.0f;
    s.morphology.hypertrophy     = nan;
    s.morphology.resilience      = inf;

    EcologicalSignals eco;
    eco.threat_pressure       = nan;
    eco.kinetic_intensity     = inf;
    eco.nutrient_availability = -0.5f;
    eco.novelty               = nan;

    const auto next = bio.step(s, eco, ComputeBudget{}, 2.0f, false);
    EXPECT_TRUE(std::isfinite(next.physiology.energy_reserve));
    EXPECT_GE(next.physiology.energy_reserve, 0.0f);
    EXPECT_LE(next.physiology.energy_reserve, 1.0f);
    EXPECT_GE(next.physiology.stamina, 0.0f);
    EXPECT_LE(next.physiology.stamina, 1.0f);
    EXPECT_GE(next.physiology.fatigue, 0.0f);
    EXPECT_LE(next.physiology.fatigue, 1.0f);
    EXPECT_GE(next.physiology.integrity, 0.0f);
    EXPECT_LE(next.physiology.integrity, 1.0f);
    EXPECT_GE(next.morphology.hypertrophy, 0.0f);
    EXPECT_LE(next.morphology.hypertrophy, 1.0f);
}

TEST(BiologyEngineTest, FatigueCapsMaxStaminaAndClearsInRecovering) {
    BiologyEngine bio;
    OrganismState s;
    s.current_behaviour = Behaviour::Idle;
    s.physiology.energy_reserve = 0.80f;
    s.physiology.fatigue = 0.80f; // Caps stamina at 1 - 0.65*0.80 = 0.48
    s.physiology.stamina = 1.0f;

    EcologicalSignals calm;
    calm.nutrient_availability = 0.8f;

    auto idleNext = bio.step(s, calm, ComputeBudget{}, 1.0f);
    EXPECT_LE(idleNext.physiology.stamina, 0.50f);

    // Now enter Recovering: fatigue clears and stamina ceiling rises
    idleNext.current_behaviour = Behaviour::Recovering;
    auto recNext = bio.step(idleNext, calm, ComputeBudget{}, 12.0f);
    EXPECT_LT(recNext.physiology.fatigue, idleNext.physiology.fatigue);
    EXPECT_GT(recNext.physiology.stamina, idleNext.physiology.stamina);
}

TEST(BiologyEngineTest, HigherQualityTierCostsMoreEnergy) {
    BiologyEngine bio;
    OrganismState base;
    base.current_behaviour = Behaviour::Idle;
    base.physiology.energy_reserve = 0.70f;

    EcologicalSignals eco;
    eco.nutrient_availability = 0.25f;

    ComputeBudget low;
    low.tier = QualityTier::Tier1_Critical;
    low.target_sim_hz = 5;
    low.max_particles = 10;
    low.enable_vascular_glow = false;

    ComputeBudget high;
    high.tier = QualityTier::Tier4_Optimal;
    high.target_sim_hz = 30;
    high.max_particles = 300;
    high.enable_vascular_glow = true;

    const auto afterLow  = bio.step(base, eco, low, 10.0f);
    const auto afterHigh = bio.step(base, eco, high, 10.0f);
    EXPECT_GT(afterLow.physiology.energy_reserve, afterHigh.physiology.energy_reserve);
}

TEST(BiologyEngineTest, OverdriveGrowsHypertrophyAndStarvationAtrophies) {
    BiologyEngine bio;
    OrganismState s;
    s.current_behaviour = Behaviour::Overdrive;
    s.physiology.energy_reserve = 0.90f;
    s.physiology.stamina = 0.95f;
    s.physiology.arousal = 0.90f;
    s.physiology.integrity = 0.95f;
    s.physiology.allostatic_load = 0.15f;
    s.morphology.hypertrophy = 0.20f;

    EcologicalSignals game;
    game.kinetic_intensity = 0.85f;
    game.threat_pressure = 0.20f;

    auto trained = s;
    for (int i = 0; i < 15; ++i) {
        trained = bio.step(trained, game, ComputeBudget{}, 2.0f);
        trained.physiology.energy_reserve = 0.90f; // Keep well-fed for hypertrophy test
        trained.physiology.stamina = 0.90f;
        trained.physiology.fatigue = 0.10f;
    }
    EXPECT_GT(trained.morphology.hypertrophy, s.morphology.hypertrophy);

    // Starvation / Dormancy atrophies muscle slowly
    trained.current_behaviour = Behaviour::Dormant;
    trained.physiology.energy_reserve = 0.05f;
    const auto starved = bio.step(trained, EcologicalSignals{}, ComputeBudget{}, 25.0f);
    EXPECT_LT(starved.morphology.hypertrophy, trained.morphology.hypertrophy);
}

TEST(BiologyEngineTest, OverdriveHeatDecaysSmoothlyPostCooldown) {
    OrganismState s;
    s.current_behaviour = Behaviour::Overdrive;
    s.physiology.arousal = 0.9f;
    EcologicalSignals eco;
    eco.kinetic_intensity = 0.9f;

    const auto hot = BiologyEngine::deriveMorphologyParams(s, eco, 0.0f, 3.0f);
    EXPECT_GT(hot.overdrive_heat, 0.90f);

    s.current_behaviour = Behaviour::Recovering;
    s.physiology.arousal = 0.2f;
    const auto cooling = BiologyEngine::deriveMorphologyParams(s, eco, hot.overdrive_heat, 2.0f);
    EXPECT_LT(cooling.overdrive_heat, hot.overdrive_heat);
    EXPECT_GT(cooling.overdrive_heat, 0.30f); // Lingering plasma glow remains visible after battle
}
