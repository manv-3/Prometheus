#include "gtest/gtest.h"
#include "prometheus/brain/BehaviourArbiter.hpp"

using prometheus::brain::ActiveEmergencies;
using prometheus::brain::BehaviourArbiter;
using prometheus::common::Behaviour;
using prometheus::common::ContextMemoryTable;
using prometheus::common::EcologicalSignals;
using prometheus::common::HostContext;
using prometheus::common::HostObservation;
using prometheus::common::OrganismState;

TEST(BehaviourArbiterTest, EntersOverdriveOnlyWhenHealthyAndFueled) {
    BehaviourArbiter arbiter;
    ContextMemoryTable expectancies;
    ActiveEmergencies emergencies;

    EcologicalSignals gameEco;
    gameEco.is_fresh          = true;
    gameEco.active_context    = HostContext::HighIntensity3D;
    gameEco.kinetic_intensity = 0.85f;
    gameEco.threat_pressure   = 0.25f;

    HostObservation obs;
    obs.is_user_active     = true;
    obs.foreground_context = HostContext::HighIntensity3D;

    // 1. Healthy organism enters Overdrive (Rage Mode)
    OrganismState healthy;
    healthy.current_behaviour          = Behaviour::Idle;
    healthy.dwell_time_seconds         = 10.0f;
    healthy.physiology.energy_reserve  = 0.85f;
    healthy.physiology.stamina         = 0.90f;
    healthy.physiology.fatigue         = 0.10f;
    healthy.physiology.arousal         = 0.80f;
    healthy.physiology.integrity       = 0.95f;
    healthy.physiology.allostatic_load = 0.15f;

    const auto dHealthy = arbiter.evaluate(healthy, gameEco, obs, expectancies, emergencies);
    EXPECT_EQ(dHealthy.behaviour, Behaviour::Overdrive);

    // 2. Exact same gaming stimulus on an exhausted/starved organism must NOT enter Overdrive
    OrganismState exhausted = healthy;
    exhausted.physiology.energy_reserve = 0.20f;
    exhausted.physiology.stamina        = 0.10f;
    exhausted.physiology.fatigue        = 0.85f;

    const auto dExhausted = arbiter.evaluate(exhausted, gameEco, obs, expectancies, emergencies);
    EXPECT_NE(dExhausted.behaviour, Behaviour::Overdrive);
    EXPECT_EQ(dExhausted.behaviour, Behaviour::Recovering);
}

TEST(BehaviourArbiterTest, OverdriveExhaustionTransitionsToRecoveringBypassingDwell) {
    BehaviourArbiter arbiter;
    ContextMemoryTable expectancies;
    ActiveEmergencies emergencies;

    OrganismState s;
    s.current_behaviour          = Behaviour::Overdrive;
    s.dwell_time_seconds         = 0.5f; // Below min_dwell_overdrive
    s.physiology.energy_reserve  = 0.70f;
    s.physiology.stamina         = 0.08f; // Exhausted below exit threshold
    s.physiology.fatigue         = 0.60f;
    s.physiology.integrity       = 0.90f;

    EcologicalSignals eco;
    eco.is_fresh = true;
    eco.kinetic_intensity = 0.90f;

    const auto d = arbiter.evaluate(s, eco, HostObservation{}, expectancies, emergencies);
    EXPECT_EQ(d.behaviour, Behaviour::Recovering);
    EXPECT_TRUE(d.transition_occurred);
}

TEST(BehaviourArbiterTest, EmergencyShieldTriggersDormantAndStressedImmediately) {
    BehaviourArbiter arbiter;
    ContextMemoryTable expectancies;
    ActiveEmergencies emergencies;

    OrganismState s;
    s.current_behaviour  = Behaviour::Exploring;
    s.dwell_time_seconds = 0.2f;
    s.physiology.integrity = 0.10f; // Critical biological collapse

    const auto dDormant = arbiter.evaluate(s, EcologicalSignals{}, HostObservation{}, expectancies, emergencies);
    EXPECT_EQ(dDormant.behaviour, Behaviour::Dormant);
    EXPECT_TRUE(dDormant.detected_emergencies.biological_collapse);

    s.physiology.integrity = 0.90f;
    EcologicalSignals threatEco;
    threatEco.is_fresh = true;
    threatEco.threat_pressure = 0.88f;
    const auto dStress = arbiter.evaluate(s, threatEco, HostObservation{}, expectancies, emergencies);
    EXPECT_EQ(dStress.behaviour, Behaviour::Stressed);
}

TEST(BehaviourArbiterTest, NegativeMemoryExpectancyDampensOverdrive) {
    BehaviourArbiter arbiter;
    ContextMemoryTable badMemory;
    badMemory.at(HostContext::HighIntensity3D).expectancy_ewma = -0.95f;

    OrganismState s;
    s.current_behaviour          = Behaviour::Idle;
    s.dwell_time_seconds         = 10.0f;
    s.physiology.energy_reserve  = 0.50f;
    s.physiology.stamina         = 0.35f;
    s.physiology.fatigue         = 0.45f; // Moderate fatigue creates strong Recovering pull
    s.physiology.arousal         = 0.50f;
    s.physiology.integrity       = 0.65f;

    EcologicalSignals borderlineGame;
    borderlineGame.is_fresh          = true;
    borderlineGame.active_context    = HostContext::HighIntensity3D;
    borderlineGame.kinetic_intensity = 0.50f;
    borderlineGame.threat_pressure   = 0.35f;

    const auto dBad = arbiter.evaluate(s, borderlineGame, HostObservation{}, badMemory, ActiveEmergencies{});
    EXPECT_NE(dBad.behaviour, Behaviour::Overdrive);
}
