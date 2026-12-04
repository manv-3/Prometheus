#include "gtest/gtest.h"
#include "prometheus/metabolism/Metabolism.hpp"
#include <algorithm>
#include <optional>

using prometheus::common::Behaviour;
using prometheus::common::ComputeBudget;
using prometheus::common::EcologicalSignals;
using prometheus::common::HostObservation;
using prometheus::common::OrganismState;
using prometheus::common::QualityTier;
using prometheus::common::RenderMode;
using prometheus::metabolism::Metabolism;
using prometheus::metabolism::MetabolismConfig;
using prometheus::metabolism::TierBudget;

static OrganismState makeState(Behaviour b, float energy = 1.0f, float integrity = 1.0f) {
    OrganismState s;
    s.current_behaviour         = b;
    s.physiology.energy_reserve = energy;
    s.physiology.integrity      = integrity;
    return s;
}

static EcologicalSignals makeEco(float threat = 0.1f, float kinetic = 0.2f) {
    EcologicalSignals e;
    e.threat_pressure   = threat;
    e.kinetic_intensity = kinetic;
    e.is_fresh          = true;
    return e;
}

TEST(MetabolismTest, DormantBehaviourGivesTier0AndDormantFrozenMode) {
    Metabolism m;
    const auto s = makeState(Behaviour::Dormant, 0.02f, 0.10f);
    const auto b = m.calculate({}, makeEco(0.0f), s, 0.05f);
    EXPECT_EQ(b.tier, QualityTier::Tier0_Dormant);
    EXPECT_EQ(b.render_mode, RenderMode::DormantFrozen);
    EXPECT_EQ(b.target_render_hz, 0u);
    EXPECT_EQ(b.max_particles, 0u);
}

TEST(MetabolismTest, DegradeIsImmediateAndRecoveryIsPaced) {
    MetabolismConfig cfg;
    cfg.tierRestoreIntervalSeconds = 2.0f;
    Metabolism m(Metabolism::defaultTiers(), cfg);

    // Drop to Tier 1 immediately
    (void)m.calculate({}, makeEco(0.75f), makeState(Behaviour::Stressed), 0.05f);
    ASSERT_EQ(m.currentTier(), QualityTier::Tier1_Critical);

    // Conditions calm down to Idle (Tier 3)
    const auto idle = makeState(Behaviour::Idle);
    (void)m.calculate({}, makeEco(0.05f), idle, 1.0f);
    EXPECT_EQ(m.currentTier(), QualityTier::Tier1_Critical); // Dwell unmet

    (void)m.calculate({}, makeEco(0.05f), idle, 1.2f);
    EXPECT_EQ(m.currentTier(), QualityTier::Tier2_Constrained); // Upgraded 1 tier only
}

TEST(MetabolismTest, FullscreenExclusiveOrGpuSaturatedTriggersStealth) {
    Metabolism m;
    const auto overdrive = makeState(Behaviour::Overdrive, 0.90f, 0.95f);
    const auto gameEco   = makeEco(0.20f, 0.90f);

    HostObservation fullGame;
    fullGame.is_fullscreen_exclusive = true;
    fullGame.is_fullscreen_any       = true;
    fullGame.gpu = HostObservation::GpuInfo{0.92f, 0.1f, 0.80f};

    const auto b = m.calculate(fullGame, gameEco, overdrive, 0.1f);
    EXPECT_EQ(b.render_mode, RenderMode::Stealth);
    EXPECT_EQ(b.target_render_hz, 0u);
    EXPECT_EQ(b.max_particles, 0u);
    EXPECT_FALSE(b.enable_vascular_glow);
    EXPECT_FALSE(b.enable_locomotion);
    EXPECT_LE(b.target_sim_hz, 5u);
}

TEST(MetabolismTest, LightFullscreenUsesCornerBadgeWhenHeadroomExists) {
    Metabolism m;
    const auto idle = makeState(Behaviour::Idle);
    HostObservation lightFull;
    lightFull.is_fullscreen_any = true;
    lightFull.gpu = HostObservation::GpuInfo{0.35f, 0.0f, 0.30f};

    const auto b = m.calculate(lightFull, makeEco(0.10f), idle, 0.1f);
    EXPECT_EQ(b.render_mode, RenderMode::CornerBadge);
    EXPECT_EQ(b.max_particles, 0u);
    EXPECT_GT(b.target_render_hz, 0u);
    EXPECT_LE(b.target_render_hz, 5u);
}

TEST(MetabolismTest, SelfOverheadCapsQualityTierDownward) {
    Metabolism m;
    HostObservation selfOver;
    selfOver.self_cpu_pct       = {4.0f, true};
    selfOver.self_private_ws_mb = {220.0f, true};

    const auto b = m.calculate(selfOver, makeEco(0.05f), makeState(Behaviour::Exploring), 0.1f);
    EXPECT_LE(static_cast<int>(b.tier), static_cast<int>(QualityTier::Tier1_Critical));
}

TEST(MetabolismTest, HardLimitsHoldAcrossExhaustiveGrid) {
    TierBudget extreme = Metabolism::defaultTiers();
    extreme.optimal.max_particles    = 999999;
    extreme.optimal.target_sim_hz    = 5000;
    extreme.optimal.target_render_hz = 5000;
    Metabolism m(extreme);

    for (int bIdx = 0; bIdx <= 7; ++bIdx) {
        const auto beh = static_cast<Behaviour>(bIdx);
        for (float threat : {0.0f, 0.4f, 0.9f}) {
            const auto budget = m.calculate({}, makeEco(threat), makeState(beh), 5.0f);
            EXPECT_LE(budget.max_particles, ComputeBudget::HARD_MAX_PARTICLES);
            EXPECT_GE(budget.target_sim_hz, ComputeBudget::HARD_MIN_SIM_HZ);
            EXPECT_LE(budget.target_sim_hz, ComputeBudget::HARD_MAX_SIM_HZ);
            EXPECT_GE(budget.target_render_hz, ComputeBudget::HARD_MIN_RENDER_HZ);
            EXPECT_LE(budget.target_render_hz, ComputeBudget::HARD_MAX_RENDER_HZ);
        }
    }
}

TEST(MetabolismTest, FixedTierModeIgnoresBehaviourAndThreat) {
    Metabolism m;
    m.setFixedTier(QualityTier::Tier2_Constrained);
    const auto b = m.calculate({}, makeEco(0.95f), makeState(Behaviour::Dormant), 0.1f);
    EXPECT_EQ(b.tier, QualityTier::Tier2_Constrained);
}
