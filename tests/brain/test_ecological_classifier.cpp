#include "gtest/gtest.h"
#include "prometheus/brain/EcologicalClassifier.hpp"

using prometheus::brain::EcologicalClassifier;
using prometheus::common::ContextMemoryTable;
using prometheus::common::HostContext;
using prometheus::common::HostObservation;

TEST(EcologicalClassifierTest, MissingSensorsNeverSubstituteZero) {
    EcologicalClassifier cls;
    ContextMemoryTable baselines;

    HostObservation allInvalid;
    const auto eco = cls.classify(allInvalid, baselines, 1.0f);
    EXPECT_FALSE(eco.is_fresh);
    EXPECT_GT(eco.threat_pressure, 0.20f); // Conservative fallback, never 0.0
}

TEST(EcologicalClassifierTest, DistinguishesGamingFromMemoryLeak) {
    ContextMemoryTable baselines;

    HostObservation gameFrame;
    gameFrame.cpu_load             = {0.62f, true};
    gameFrame.ram_commit_ratio     = {0.54f, true};
    gameFrame.page_fault_rate_norm = {0.03f, true};
    gameFrame.gpu                  = HostObservation::GpuInfo{0.75f, 0.15f, 0.55f};
    gameFrame.thermal              = HostObservation::ThermalInfo{0.72f, false};
    gameFrame.input_cadence        = {0.90f, true};
    gameFrame.is_user_active       = true;
    gameFrame.foreground_context   = HostContext::HighIntensity3D;

    EcologicalClassifier gameCls;
    prometheus::common::EcologicalSignals gameEco{};
    for (int i = 0; i < 20; ++i) {
        gameEco = gameCls.classify(gameFrame, baselines, 1.0f);
    }

    EcologicalClassifier leakCls;
    prometheus::common::EcologicalSignals leakEco{};
    for (int i = 0; i < 64; ++i) {
        const float t = static_cast<float>(i) / 63.0f;
        HostObservation leakFrame;
        leakFrame.cpu_load             = {0.35f + 0.30f * t, true};
        leakFrame.ram_commit_ratio     = {0.45f + 0.52f * t, true};
        leakFrame.page_fault_rate_norm = {0.10f + 0.88f * t, true};
        leakFrame.foreground_context   = HostContext::Productivity;
        leakFrame.input_cadence        = {0.20f, true};
        leakEco = leakCls.classify(leakFrame, baselines, 1.0f);
    }

    EXPECT_GT(gameEco.kinetic_intensity, 0.65f);
    EXPECT_LT(gameEco.threat_pressure, 0.45f);

    EXPECT_GT(leakEco.threat_pressure, 0.75f);
    EXPECT_LT(leakEco.kinetic_intensity, 0.25f);
}

TEST(EcologicalClassifierTest, HabituatesSteadyRamButNeverPageFaultThrashing) {
    EcologicalClassifier clsSteady;
    EcologicalClassifier clsThrash;

    ContextMemoryTable lowBase;
    ContextMemoryTable highRamBase;
    highRamBase.at(HostContext::Productivity).baseline_ram = 0.80f;

    HostObservation steadyHigh;
    steadyHigh.cpu_load             = {0.25f, true};
    steadyHigh.ram_commit_ratio     = {0.72f, true};
    steadyHigh.page_fault_rate_norm = {0.01f, true};
    steadyHigh.foreground_context   = HostContext::Productivity;

    const auto lowRes  = clsSteady.classify(steadyHigh, lowBase, 1.0f);
    const auto habRes  = clsThrash.classify(steadyHigh, highRamBase, 1.0f);
    EXPECT_LT(habRes.threat_pressure, lowRes.threat_pressure);

    // Now add page-fault thrashing: habituation must NOT suppress threat
    steadyHigh.page_fault_rate_norm = {0.85f, true};
    EcologicalClassifier a, b;
    const auto thrashLow = a.classify(steadyHigh, lowBase, 1.0f);
    const auto thrashHab = b.classify(steadyHigh, highRamBase, 1.0f);
    EXPECT_FLOAT_EQ(thrashLow.threat_pressure, thrashHab.threat_pressure);
}

TEST(EcologicalClassifierTest, SelfOverheadPenaltyEscalatesThreat) {
    EcologicalClassifier cls;
    ContextMemoryTable baselines;

    HostObservation selfHeavy;
    selfHeavy.cpu_load           = {0.10f, true};
    selfHeavy.ram_commit_ratio   = {0.20f, true};
    selfHeavy.self_cpu_pct       = {4.00f, true}; // Above 2.0% soft cap
    selfHeavy.self_private_ws_mb = {220.0f, true};

    const auto eco = cls.classify(selfHeavy, baselines, 2.0f);
    EXPECT_GT(eco.threat_pressure, 0.65f);
}
