#include "gtest/gtest.h"
#include "prometheus/ui/LocomotionEngine.hpp"
#include <cmath>
#include <limits>

using prometheus::common::Behaviour;
using prometheus::common::QualityTier;
using prometheus::common::RenderMode;
using prometheus::ui::LocomotionEngine;
using prometheus::ui::LocomotionInput;
using prometheus::ui::LocomotionMode;
using prometheus::ui::LocomotionOutput;

static LocomotionInput makeBaseInput() {
    LocomotionInput in{};
    in.dtSeconds          = 1.0f / 60.0f;
    in.behaviour          = Behaviour::Idle;
    in.tier               = QualityTier::Tier3_Nominal;
    in.renderMode         = RenderMode::Full;
    in.dormant            = false;
    in.energy             = 0.9f;
    in.curiosity          = 0.7f;
    in.stress             = 0.1f;
    in.fatigue            = 0.1f;
    in.hypertrophy        = 0.2f;
    in.arousal            = 0.2f;
    in.locomotionEnabled  = true;
    in.windowX            = 600.0f;
    in.windowY            = 400.0f;
    in.stageWidth         = 280.0f;
    in.stageHeight        = 300.0f;
    in.charBottomOffsetY  = 185.0f;
    in.workLeft           = 0.0f;
    in.workTop            = 0.0f;
    in.workWidth          = 1920.0f;
    in.workHeight         = 1040.0f;
    return in;
}

TEST(LocomotionEngineTest, DeterminismWithIdenticalSeedAndInputs) {
    LocomotionEngine a(12345u);
    LocomotionEngine b(12345u);

    LocomotionInput inA = makeBaseInput();
    inA.behaviour = Behaviour::Exploring;
    inA.tier      = QualityTier::Tier4_Optimal;
    LocomotionInput inB = inA;

    for (int i = 0; i < 600; ++i) {
        const auto outA = a.step(inA);
        const auto outB = b.step(inB);
        EXPECT_EQ(outA.mode, outB.mode);
        EXPECT_EQ(outA.isWalking, outB.isWalking);
        EXPECT_FLOAT_EQ(outA.targetWindowX, outB.targetWindowX);
        if (outA.shouldMoveWindow) {
            inA.windowX = outA.targetWindowX;
            inB.windowX = outB.targetWindowX;
        }
    }
}

TEST(LocomotionEngineTest, DormancyAndStealthImmediatelyHaltAllMotion) {
    for (RenderMode rm : {RenderMode::DormantFrozen, RenderMode::Stealth}) {
        LocomotionEngine engine(42u);
        LocomotionInput in = makeBaseInput();
        in.behaviour = Behaviour::Exploring;
        in.tier      = QualityTier::Tier4_Optimal;

        bool walked = false;
        for (int i = 0; i < 400; ++i) {
            const auto out = engine.step(in);
            if (out.shouldMoveWindow) in.windowX = out.targetWindowX;
            if (out.isWalking && out.walkIntensity > 0.2f) {
                walked = true;
                break;
            }
        }
        ASSERT_TRUE(walked);

        in.renderMode = rm;
        in.dormant    = (rm == RenderMode::DormantFrozen);
        const auto stopped = engine.step(in);
        EXPECT_EQ(stopped.mode, LocomotionMode::Stationary);
        EXPECT_FALSE(stopped.isWalking);
        EXPECT_FALSE(stopped.needsContinuousTick);
        EXPECT_FLOAT_EQ(stopped.walkIntensity, 0.0f);
    }
}

TEST(LocomotionEngineTest, StressedAndRecoveringNeverWalkAndOverdriveProwls) {
    for (Behaviour b : {Behaviour::Stressed, Behaviour::Recovering}) {
        LocomotionEngine engine(99u);
        LocomotionInput in = makeBaseInput();
        in.behaviour = b;
        for (int i = 0; i < 900; ++i) {
            EXPECT_FALSE(engine.step(in).isWalking);
        }
    }

    // Overdrive prowls when visible on desktop
    LocomotionEngine prowlEng(7u);
    LocomotionInput in = makeBaseInput();
    in.behaviour = Behaviour::Overdrive;
    in.tier      = QualityTier::Tier4_Optimal;
    in.arousal   = 0.90f;
    bool prowled = false;
    for (int i = 0; i < 600; ++i) {
        const auto out = prowlEng.step(in);
        if (out.mode == LocomotionMode::OverdriveProwl) {
            prowled = true;
            break;
        }
    }
    EXPECT_TRUE(prowled);
}

TEST(LocomotionEngineTest, FatigueDampsWalkingSpeed) {
    auto measureSpeed = [](float fatigue) {
        LocomotionEngine eng(7u);
        LocomotionInput in = makeBaseInput();
        in.behaviour = Behaviour::Exploring;
        in.tier      = QualityTier::Tier4_Optimal;
        in.fatigue   = fatigue;
        for (int i = 0; i < 600; ++i) {
            const auto out = eng.step(in);
            if (out.isWalking) return out.walkSpeedPxPerSec;
        }
        return 0.0f;
    };
    EXPECT_GT(measureSpeed(0.05f), measureSpeed(0.85f));
}

TEST(LocomotionEngineTest, DragSpringSwayAndEdgePeekWorkAsDesigned) {
    LocomotionEngine engine(1u);
    LocomotionInput in = makeBaseInput();
    in.dragging = true;
    in.windowX  = 100.0f;
    EXPECT_EQ(engine.step(in).mode, LocomotionMode::Dragging);

    in.windowX = 6.0f;
    EXPECT_EQ(engine.step(in).edgePeekSide, -1);

    in.dragging = false;
    LocomotionOutput out{};
    for (int i = 0; i < 60; ++i) {
        out = engine.step(in);
        if (out.shouldMoveWindow) in.windowX = out.targetWindowX;
    }
    EXPECT_EQ(out.mode, LocomotionMode::EdgePeek);
    EXPECT_EQ(out.facingDir, 1);
}

TEST(LocomotionEngineTest, CursorGazeTracksInObservingAndTaskbarSitsInIdle) {
    LocomotionEngine eng(31u);
    LocomotionInput in = makeBaseInput();
    in.behaviour   = Behaviour::Observing;
    in.cursorValid = true;
    in.cursorX     = 950.0f;
    LocomotionOutput out{};
    for (int i = 0; i < 45; ++i) out = eng.step(in);
    EXPECT_EQ(out.mode, LocomotionMode::ObserveGaze);
    EXPECT_GT(out.gazeLeanDeg, 1.5f);

    LocomotionEngine sitEng(21u);
    LocomotionInput sitIn = makeBaseInput();
    sitIn.windowY = 1040.0f - sitIn.charBottomOffsetY;
    sitIn.behaviour = Behaviour::Idle;
    EXPECT_TRUE(sitEng.step(sitIn).isSitting);
}
