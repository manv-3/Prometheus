#pragma once

#include "prometheus/common/ComputeBudget.hpp"
#include "prometheus/common/OrganismState.hpp"
#include <cstdint>
#include <random>

namespace prometheus::ui {

enum class LocomotionMode : uint8_t {
    Stationary = 0,
    IdleWander,
    ExplorePatrol,
    OverdriveProwl,
    ObserveGaze,
    Dragging,
    EdgePeek
};

struct LocomotionConfig {
    float edgeTurnThresholdPx{28.0f};
    float edgeSnapThresholdPx{14.0f};
    float edgeUnsnapThresholdPx{34.0f};
    float edgeTuckPx{34.0f};
    float edgeUnsnapCooldownSec{0.35f};

    float taskbarSnapBandPx{22.0f};

    float idlePauseMinSec{5.5f};
    float idlePauseMaxSec{10.5f};
    float idleWalkMinPx{75.0f};
    float idleWalkMaxPx{165.0f};
    float idleSpeedPxPerSec{50.0f};

    float explorePauseMinSec{1.2f};
    float explorePauseMaxSec{3.2f};
    float exploreWalkMinPx{140.0f};
    float exploreWalkMaxPx{320.0f};
    float exploreBaseSpeedPxPerSec{90.0f};
    float exploreLiteSpeedScale{0.58f};
    float exploreLiteDistScale{0.60f};
    float exploreLitePauseScale{2.0f};

    float swaySpringFreqHz{2.6f};
    float swayDampingRatio{0.38f};
    float swayMaxRotDeg{22.0f};
    float swayVelToRotGain{0.022f};
    float swayMaxOffsetX{12.0f};
    float swayMaxOffsetY{10.0f};
    float swayVelToOffsetXGain{0.012f};
    float swayVelToOffsetYGain{0.010f};
    float swayVelFilterHz{12.0f};

    float gazeMaxRotDeg{6.5f};
    float gazeMaxShiftX{6.0f};
    float gazeDeadzonePx{32.0f};
    float gazeSmoothHz{8.0f};

    float walkStepBaseHz{1.6f};
    float walkStepSpeedFactor{0.012f};
    float walkIntensityAttackPerSec{5.0f};
    float walkIntensityReleasePerSec{6.0f};
};

struct LocomotionInput {
    float dtSeconds{0.0f};

    common::Behaviour   behaviour{common::Behaviour::Idle};
    common::QualityTier tier{common::QualityTier::Tier3_Nominal};
    common::RenderMode  renderMode{common::RenderMode::Full};
    bool  dormant{false};
    float energy{1.0f};
    float curiosity{0.5f};
    float stress{0.0f};
    float fatigue{0.0f};
    float hypertrophy{0.2f};
    float arousal{0.2f};

    bool locomotionEnabled{true};
    bool dragging{false};
    bool interactionBlocked{false};

    float windowX{0.0f};
    float windowY{0.0f};
    float stageWidth{280.0f};
    float stageHeight{300.0f};
    float charBottomOffsetY{185.0f};

    float workLeft{0.0f};
    float workTop{0.0f};
    float workWidth{1920.0f};
    float workHeight{1040.0f};

    float cursorX{0.0f};
    float cursorY{0.0f};
    bool  cursorValid{false};
};

struct LocomotionOutput {
    LocomotionMode mode{LocomotionMode::Stationary};

    bool  shouldMoveWindow{false};
    float targetWindowX{0.0f};

    bool  isWalking{false};
    int   facingDir{1};
    float walkPhase{0.0f};
    float walkIntensity{0.0f};
    float walkSpeedPxPerSec{0.0f};

    float swayRotationDeg{0.0f};
    float swayOffsetX{0.0f};
    float swayOffsetY{0.0f};

    float gazeLeanDeg{0.0f};
    float gazeShiftX{0.0f};

    int   edgePeekSide{0};
    bool  isSitting{false};

    bool  needsContinuousTick{false};
};

class LocomotionEngine {
public:
    explicit LocomotionEngine(uint32_t seed = 0x50524F4Du,
                              LocomotionConfig config = LocomotionConfig{}) noexcept;

    [[nodiscard]] LocomotionOutput step(const LocomotionInput& input) noexcept;
    void reset(uint32_t seed = 0x50524F4Du) noexcept;

    [[nodiscard]] const LocomotionConfig& config() const noexcept { return cfg_; }
    [[nodiscard]] const LocomotionOutput& lastOutput() const noexcept { return out_; }

private:
    float randUnit() noexcept;
    float randRange(float minVal, float maxVal) noexcept;

    void scheduleNextWalk(common::Behaviour behaviour,
                          common::QualityTier tier,
                          bool initial) noexcept;
    void startWalk(common::Behaviour behaviour,
                   common::QualityTier tier,
                   float curiosity,
                   float energy,
                   float fatigue,
                   float arousal,
                   float windowX,
                   float minWinX,
                   float maxWinX) noexcept;
    void stopWalk() noexcept;

    void updateSwaySpring(float dt,
                          bool highFidelity,
                          float targetRot,
                          float targetOffX,
                          float targetOffY) noexcept;

    LocomotionConfig cfg_{};
    std::mt19937     rng_;
    LocomotionOutput out_{};

    bool  walking_{false};
    int   walkDir_{1};
    int   forcedNextDir_{0};
    float remainingWalkPx_{0.0f};
    float activeSpeedPxPerSec_{0.0f};
    float walkCooldownSec_{2.0f};
    float walkPhase_{0.0f};
    float walkIntensity_{0.0f};
    int   facingDir_{1};
    bool  hasVirtualX_{false};
    float virtualWinX_{0.0f};
    float lastAppliedWinX_{0.0f};

    bool  wasDragging_{false};
    float prevWinX_{0.0f};
    float prevWinY_{0.0f};
    float filteredVx_{0.0f};
    float filteredVy_{0.0f};
    float swayRot_{0.0f};
    float swayRotVel_{0.0f};
    float swayOffX_{0.0f};
    float swayOffXVel_{0.0f};
    float swayOffY_{0.0f};
    float swayOffYVel_{0.0f};

    int   edgePeekSide_{0};
    float edgeCooldownSec_{0.0f};

    float gazeLean_{0.0f};
    float gazeShiftX_{0.0f};
};

[[nodiscard]] const char* locomotionModeToString(LocomotionMode mode) noexcept;

} // namespace prometheus::ui
