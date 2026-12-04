#pragma once

#include "prometheus/common/OrganismSnapshot.hpp"
#include "prometheus/ui/LocomotionEngine.hpp"
#include <QObject>
#include <QString>
#include <QVariantList>
#include <memory>

namespace prometheus::ui {

/**
 * @brief Thin QObject ViewModel bridging immutable OrganismSnapshots to QML
 *        and OrganismBodyItem. Never touches simulation internals directly.
 */
class OrganismViewModel : public QObject {
    Q_OBJECT

    // ---- Fast Physiology [0.0, 1.0] ----
    Q_PROPERTY(float energyReserve     READ energyReserve     NOTIFY snapshotChanged)
    Q_PROPERTY(float stamina           READ stamina           NOTIFY snapshotChanged)
    Q_PROPERTY(float fatigue           READ fatigue           NOTIFY snapshotChanged)
    Q_PROPERTY(float arousal           READ arousal           NOTIFY snapshotChanged)
    Q_PROPERTY(float allostaticLoad    READ allostaticLoad    NOTIFY snapshotChanged)
    Q_PROPERTY(float integrity         READ integrity         NOTIFY snapshotChanged)
    Q_PROPERTY(float hunger            READ hunger            NOTIFY snapshotChanged)
    Q_PROPERTY(float internalStability READ internalStability NOTIFY snapshotChanged)

    // ---- Slow Morphology & Lineage ----
    Q_PROPERTY(float  hypertrophy   READ hypertrophy   NOTIFY snapshotChanged)
    Q_PROPERTY(float  resilience    READ resilience    NOTIFY snapshotChanged)
    Q_PROPERTY(float  overdriveHeat READ overdriveHeat NOTIFY snapshotChanged)
    Q_PROPERTY(int    generation    READ generation    NOTIFY snapshotChanged)
    Q_PROPERTY(int    totalRebirths READ totalRebirths NOTIFY snapshotChanged)
    Q_PROPERTY(double ageSeconds    READ ageSeconds    NOTIFY snapshotChanged)

    // ---- Constrained Traits [0.1, 0.9] ----
    Q_PROPERTY(float traitMuscularity READ traitMuscularity NOTIFY snapshotChanged)
    Q_PROPERTY(float traitHardiness   READ traitHardiness   NOTIFY snapshotChanged)
    Q_PROPERTY(float traitEfficiency  READ traitEfficiency  NOTIFY snapshotChanged)
    Q_PROPERTY(float traitSensitivity READ traitSensitivity NOTIFY snapshotChanged)

    // ---- 4D Ecological Umwelt ----
    Q_PROPERTY(float   threatPressure       READ threatPressure       NOTIFY snapshotChanged)
    Q_PROPERTY(float   kineticIntensity     READ kineticIntensity     NOTIFY snapshotChanged)
    Q_PROPERTY(float   nutrientAvailability READ nutrientAvailability NOTIFY snapshotChanged)
    Q_PROPERTY(float   novelty              READ novelty              NOTIFY snapshotChanged)
    Q_PROPERTY(QString activeContext        READ activeContext        NOTIFY snapshotChanged)

    // ---- Behaviour & Budget ----
    Q_PROPERTY(QString behaviour       READ behaviour       NOTIFY snapshotChanged)
    Q_PROPERTY(int     qualityTier     READ qualityTier     NOTIFY snapshotChanged)
    Q_PROPERTY(QString renderMode      READ renderMode      NOTIFY snapshotChanged)
    Q_PROPERTY(int     targetRenderHz  READ targetRenderHz  NOTIFY snapshotChanged)
    Q_PROPERTY(int     activeParticles READ activeParticles NOTIFY snapshotChanged)
    Q_PROPERTY(float   measuredSimHz   READ measuredSimHz   NOTIFY snapshotChanged)
    Q_PROPERTY(float   simTimeSeconds  READ simTimeSeconds  NOTIFY snapshotChanged)

    // ---- Host & Self Telemetry ----
    Q_PROPERTY(float hostCpuPct   READ hostCpuPct   NOTIFY snapshotChanged)
    Q_PROPERTY(float hostRamPct   READ hostRamPct   NOTIFY snapshotChanged)
    Q_PROPERTY(float hostGpuPct   READ hostGpuPct   NOTIFY snapshotChanged)
    Q_PROPERTY(float hostVramPct  READ hostVramPct  NOTIFY snapshotChanged)
    Q_PROPERTY(bool  hostCpuValid READ hostCpuValid NOTIFY snapshotChanged)
    Q_PROPERTY(bool  hostRamValid READ hostRamValid NOTIFY snapshotChanged)
    Q_PROPERTY(bool  hostGpuValid READ hostGpuValid NOTIFY snapshotChanged)
    Q_PROPERTY(float selfCpuPct   READ selfCpuPct   NOTIFY snapshotChanged)
    Q_PROPERTY(float selfMemoryMb READ selfMemoryMb NOTIFY snapshotChanged)
    Q_PROPERTY(bool  isFullscreen READ isFullscreen NOTIFY snapshotChanged)

    // ---- Mode Flags ----
    Q_PROPERTY(bool syntheticMode READ syntheticMode NOTIFY snapshotChanged)
    Q_PROPERTY(bool dormant       READ dormant       NOTIFY snapshotChanged)
    Q_PROPERTY(bool stealth       READ stealth       NOTIFY snapshotChanged)
    Q_PROPERTY(bool cornerBadge   READ cornerBadge   NOTIFY snapshotChanged)

    // ---- Derived Animation Helpers ----
    Q_PROPERTY(QString animState READ animState NOTIFY snapshotChanged)
    Q_PROPERTY(float   animPulse READ animPulse NOTIFY snapshotChanged)

    // ---- Genesis Body Archetype ----
    Q_PROPERTY(QString      archetypeId         READ archetypeId         NOTIFY archetypeChanged)
    Q_PROPERTY(QString      archetypeName       READ archetypeName       NOTIFY archetypeChanged)
    Q_PROPERTY(QVariantList availableArchetypes READ availableArchetypes CONSTANT)

    // ---- Locomotion & Moving Gait ----
    Q_PROPERTY(bool    locomotionEnabled   READ locomotionEnabled   WRITE setLocomotionEnabled NOTIFY locomotionConfigChanged)
    Q_PROPERTY(QString locomotionMode      READ locomotionMode      NOTIFY locomotionChanged)
    Q_PROPERTY(bool    isWalking           READ isWalking           NOTIFY locomotionChanged)
    Q_PROPERTY(int     facingDir           READ facingDir           NOTIFY locomotionChanged)
    Q_PROPERTY(float   walkPhase           READ walkPhase           NOTIFY locomotionChanged)
    Q_PROPERTY(float   walkIntensity       READ walkIntensity       NOTIFY locomotionChanged)
    Q_PROPERTY(float   walkSpeed           READ walkSpeed           NOTIFY locomotionChanged)
    Q_PROPERTY(float   swayRotation        READ swayRotation        NOTIFY locomotionChanged)
    Q_PROPERTY(float   swayOffsetX         READ swayOffsetX         NOTIFY locomotionChanged)
    Q_PROPERTY(float   swayOffsetY         READ swayOffsetY         NOTIFY locomotionChanged)
    Q_PROPERTY(float   gazeLean            READ gazeLean            NOTIFY locomotionChanged)
    Q_PROPERTY(float   gazeShiftX          READ gazeShiftX          NOTIFY locomotionChanged)
    Q_PROPERTY(int     edgePeekSide        READ edgePeekSide        NOTIFY locomotionChanged)
    Q_PROPERTY(bool    isSitting           READ isSitting           NOTIFY locomotionChanged)
    Q_PROPERTY(bool    locomotionNeedsTick READ locomotionNeedsTick NOTIFY locomotionChanged)
    Q_PROPERTY(float   targetWindowX       READ targetWindowX       NOTIFY locomotionChanged)

public:
    explicit OrganismViewModel(QObject* parent = nullptr);
    OrganismViewModel(bool enablePersistence,
                      const QString& settingsFilePath,
                      QObject* parent = nullptr);

    // Physiology
    [[nodiscard]] float energyReserve()     const noexcept;
    [[nodiscard]] float stamina()           const noexcept;
    [[nodiscard]] float fatigue()           const noexcept;
    [[nodiscard]] float arousal()           const noexcept;
    [[nodiscard]] float allostaticLoad()    const noexcept;
    [[nodiscard]] float integrity()         const noexcept;
    [[nodiscard]] float hunger()            const noexcept;
    [[nodiscard]] float internalStability() const noexcept;

    // Morphology & Lineage
    [[nodiscard]] float  hypertrophy()   const noexcept;
    [[nodiscard]] float  resilience()    const noexcept;
    [[nodiscard]] float  overdriveHeat() const noexcept;
    [[nodiscard]] int    generation()    const noexcept;
    [[nodiscard]] int    totalRebirths() const noexcept;
    [[nodiscard]] double ageSeconds()    const noexcept;

    // Traits
    [[nodiscard]] float traitMuscularity() const noexcept;
    [[nodiscard]] float traitHardiness()   const noexcept;
    [[nodiscard]] float traitEfficiency()  const noexcept;
    [[nodiscard]] float traitSensitivity() const noexcept;

    // Ecology
    [[nodiscard]] float   threatPressure()       const noexcept;
    [[nodiscard]] float   kineticIntensity()     const noexcept;
    [[nodiscard]] float   nutrientAvailability() const noexcept;
    [[nodiscard]] float   novelty()              const noexcept;
    [[nodiscard]] QString activeContext()        const noexcept;

    // Behaviour & Budget
    [[nodiscard]] QString behaviour()       const noexcept;
    [[nodiscard]] int     qualityTier()     const noexcept;
    [[nodiscard]] QString renderMode()      const noexcept;
    [[nodiscard]] int     targetRenderHz()  const noexcept;
    [[nodiscard]] int     activeParticles() const noexcept;
    [[nodiscard]] float   measuredSimHz()   const noexcept;
    [[nodiscard]] float   simTimeSeconds()  const noexcept;

    // Host & Self
    [[nodiscard]] float hostCpuPct()   const noexcept;
    [[nodiscard]] float hostRamPct()   const noexcept;
    [[nodiscard]] float hostGpuPct()   const noexcept;
    [[nodiscard]] float hostVramPct()  const noexcept;
    [[nodiscard]] bool  hostCpuValid() const noexcept;
    [[nodiscard]] bool  hostRamValid() const noexcept;
    [[nodiscard]] bool  hostGpuValid() const noexcept;
    [[nodiscard]] float selfCpuPct()   const noexcept;
    [[nodiscard]] float selfMemoryMb() const noexcept;
    [[nodiscard]] bool  isFullscreen() const noexcept;

    // Flags
    [[nodiscard]] bool syntheticMode() const noexcept;
    [[nodiscard]] bool dormant()       const noexcept;
    [[nodiscard]] bool stealth()       const noexcept;
    [[nodiscard]] bool cornerBadge()   const noexcept;

    // Animation helpers
    [[nodiscard]] QString animState() const noexcept;
    [[nodiscard]] float   animPulse() const noexcept;

    // Archetype
    [[nodiscard]] QString      archetypeId()         const noexcept;
    [[nodiscard]] QString      archetypeName()       const noexcept;
    [[nodiscard]] QVariantList availableArchetypes() const;
    [[nodiscard]] common::BodyArchetype startupArchetype() const noexcept { return startupArchetype_; }

    // Locomotion
    [[nodiscard]] bool    locomotionEnabled()   const noexcept { return locomotionEnabled_; }
    [[nodiscard]] QString locomotionMode()      const noexcept;
    [[nodiscard]] bool    isWalking()           const noexcept { return locomotionOutput_.isWalking; }
    [[nodiscard]] int     facingDir()           const noexcept { return locomotionOutput_.facingDir; }
    [[nodiscard]] float   walkPhase()           const noexcept { return locomotionOutput_.walkPhase; }
    [[nodiscard]] float   walkIntensity()       const noexcept { return locomotionOutput_.walkIntensity; }
    [[nodiscard]] float   walkSpeed()           const noexcept { return locomotionOutput_.walkSpeedPxPerSec; }
    [[nodiscard]] float   swayRotation()        const noexcept { return locomotionOutput_.swayRotationDeg; }
    [[nodiscard]] float   swayOffsetX()         const noexcept { return locomotionOutput_.swayOffsetX; }
    [[nodiscard]] float   swayOffsetY()         const noexcept { return locomotionOutput_.swayOffsetY; }
    [[nodiscard]] float   gazeLean()            const noexcept { return locomotionOutput_.gazeLeanDeg; }
    [[nodiscard]] float   gazeShiftX()          const noexcept { return locomotionOutput_.gazeShiftX; }
    [[nodiscard]] int     edgePeekSide()        const noexcept { return locomotionOutput_.edgePeekSide; }
    [[nodiscard]] bool    isSitting()           const noexcept { return locomotionOutput_.isSitting; }
    [[nodiscard]] bool    locomotionNeedsTick() const noexcept { return locomotionOutput_.needsContinuousTick; }
    [[nodiscard]] float   targetWindowX()       const noexcept { return locomotionOutput_.targetWindowX; }

    void setLocomotionEnabled(bool enabled);

    /// Thread-safe snapshot read for Scene Graph sync (OrganismBodyItem).
    [[nodiscard]] std::shared_ptr<const common::OrganismSnapshot> snapshotPtr() const noexcept {
        return snapshot_;
    }

public slots:
    void onSnapshotPublished(std::shared_ptr<const common::OrganismSnapshot> snapshot);

    Q_INVOKABLE bool selectArchetype(const QString& id);
    Q_INVOKABLE void toggleLocomotion();
    Q_INVOKABLE bool stepLocomotion(
        float dtSeconds,
        float windowX,
        float windowY,
        float stageWidth,
        float stageHeight,
        float charBottomOffsetY,
        float workLeft,
        float workTop,
        float workWidth,
        float workHeight,
        bool dragging,
        bool interactionBlocked);

signals:
    void snapshotChanged();
    void archetypeChanged();
    void archetypeRequested(prometheus::common::BodyArchetype archetype);
    void locomotionChanged();
    void locomotionConfigChanged();

private:
    void loadPreferences();
    void savePreferences() const;

    std::shared_ptr<const common::OrganismSnapshot> snapshot_;

    bool  hasBaseline_{false};
    float prevThreat_{0.0f};
    float trailingThreat_{0.0f};
    float animPulse_{0.0f};
    QString animState_{QStringLiteral("idle")};

    bool                  persistenceEnabled_{true};
    QString               settingsFilePath_;
    common::BodyArchetype startupArchetype_{common::BodyArchetype::Quadruped};
    QString               archetypeId_{QStringLiteral("quadruped")};

    bool             locomotionEnabled_{true};
    LocomotionEngine locomotionEngine_{};
    LocomotionOutput locomotionOutput_{};
};

} // namespace prometheus::ui
