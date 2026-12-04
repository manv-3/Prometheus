#include "prometheus/ui/OrganismViewModel.hpp"
#include <QCursor>
#include <QGuiApplication>
#include <QMetaType>
#include <QSettings>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <cmath>

Q_DECLARE_METATYPE(std::shared_ptr<const prometheus::common::OrganismSnapshot>)

namespace prometheus::ui {

namespace {

struct ArchetypeDescriptor {
    common::BodyArchetype archetype;
    const char*           id;
    const char*           name;
    const char*           tagline;
    const char*           accent;
};

constexpr std::array<ArchetypeDescriptor, 3> kArchetypes{{
    {common::BodyArchetype::Quadruped,    "quadruped", "Quadruped Sentinel", "Four-limbed predator hull & dorsal spine crest", "#2ef0b8"},
    {common::BodyArchetype::Biped,        "biped",     "Biped Vanguard",     "Upright muscular sentinel with pauldrons & visor", "#38b6ff"},
    {common::BodyArchetype::SymbiontCore, "symbiont",  "Symbiont Core",      "Floating bio-nucleus with shields & tendrils",     "#ff6b52"},
}};

const ArchetypeDescriptor* findById(const QString& id) noexcept {
    for (const auto& a : kArchetypes) {
        if (id == QLatin1String(a.id)) return &a;
    }
    return nullptr;
}

const ArchetypeDescriptor& findByEnum(common::BodyArchetype a) noexcept {
    for (const auto& desc : kArchetypes) {
        if (desc.archetype == a) return desc;
    }
    return kArchetypes[0];
}

std::unique_ptr<QSettings> makeSettings(const QString& path) {
    if (!path.isEmpty()) {
        return std::make_unique<QSettings>(path, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(
        QStringLiteral("Prometheus"), QStringLiteral("PrometheusDesktop"));
}

float sanitize01(float v) noexcept {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

QString behaviourToString(common::Behaviour b) noexcept {
    switch (b) {
        case common::Behaviour::Dormant:    return QStringLiteral("Dormant");
        case common::Behaviour::Stressed:   return QStringLiteral("Stressed");
        case common::Behaviour::Recovering: return QStringLiteral("Recovering");
        case common::Behaviour::Foraging:   return QStringLiteral("Foraging");
        case common::Behaviour::Idle:       return QStringLiteral("Idle");
        case common::Behaviour::Observing:  return QStringLiteral("Observing");
        case common::Behaviour::Exploring:  return QStringLiteral("Exploring");
        case common::Behaviour::Overdrive:  return QStringLiteral("Overdrive");
        default:                            return QStringLiteral("Idle");
    }
}

QString renderModeToString(common::RenderMode m) noexcept {
    switch (m) {
        case common::RenderMode::DormantFrozen: return QStringLiteral("DormantFrozen");
        case common::RenderMode::Stealth:       return QStringLiteral("Stealth");
        case common::RenderMode::CornerBadge:   return QStringLiteral("CornerBadge");
        case common::RenderMode::Reduced:       return QStringLiteral("Reduced");
        case common::RenderMode::Full:          return QStringLiteral("Full");
        default:                                return QStringLiteral("Full");
    }
}

QString contextToString(common::HostContext c) noexcept {
    switch (c) {
        case common::HostContext::DesktopIdle:     return QStringLiteral("DesktopIdle");
        case common::HostContext::Productivity:    return QStringLiteral("Productivity");
        case common::HostContext::MediaPlayback:   return QStringLiteral("MediaPlayback");
        case common::HostContext::HighIntensity3D: return QStringLiteral("HighIntensity3D");
        case common::HostContext::Unknown:
        default:                                   return QStringLiteral("Unknown");
    }
}

QString computeAnimState(common::Behaviour b, common::QualityTier tier) noexcept {
    const int t = static_cast<int>(tier);
    switch (b) {
        case common::Behaviour::Dormant:    return QStringLiteral("dormant");
        case common::Behaviour::Stressed:   return (t <= 1) ? QStringLiteral("stressed_critical") : QStringLiteral("stressed_mild");
        case common::Behaviour::Recovering: return (t <= 1) ? QStringLiteral("rest_deep") : QStringLiteral("rest_light");
        case common::Behaviour::Foraging:   return QStringLiteral("forage");
        case common::Behaviour::Idle:       return QStringLiteral("idle");
        case common::Behaviour::Observing:  return QStringLiteral("alert");
        case common::Behaviour::Exploring:  return (t >= 3) ? QStringLiteral("explore_full") : QStringLiteral("explore_lite");
        case common::Behaviour::Overdrive:  return QStringLiteral("overdrive");
        default:                            return QStringLiteral("idle");
    }
}

float computeAnimPulse(float current, float prev, float trailing) noexcept {
    const float tickSpike = std::max(0.0f, current - prev) * 5.0f;
    const float baseRise  = std::max(0.0f, current - trailing) * 4.0f;
    return std::clamp(std::max(tickSpike, baseRise), 0.0f, 1.0f);
}

bool nearlyEqual(float a, float b, float eps = 1e-4f) noexcept {
    return std::abs(a - b) <= eps;
}

bool locomotionOutputsEqual(const LocomotionOutput& a, const LocomotionOutput& b) noexcept {
    return a.mode == b.mode &&
           a.shouldMoveWindow == b.shouldMoveWindow &&
           nearlyEqual(a.targetWindowX, b.targetWindowX, 0.25f) &&
           a.isWalking == b.isWalking &&
           a.facingDir == b.facingDir &&
           nearlyEqual(a.walkPhase, b.walkPhase, 1e-3f) &&
           nearlyEqual(a.walkIntensity, b.walkIntensity, 1e-3f) &&
           nearlyEqual(a.walkSpeedPxPerSec, b.walkSpeedPxPerSec, 0.1f) &&
           nearlyEqual(a.swayRotationDeg, b.swayRotationDeg, 1e-2f) &&
           nearlyEqual(a.swayOffsetX, b.swayOffsetX, 1e-2f) &&
           nearlyEqual(a.swayOffsetY, b.swayOffsetY, 1e-2f) &&
           nearlyEqual(a.gazeLeanDeg, b.gazeLeanDeg, 1e-2f) &&
           nearlyEqual(a.gazeShiftX, b.gazeShiftX, 1e-2f) &&
           a.edgePeekSide == b.edgePeekSide &&
           a.isSitting == b.isSitting &&
           a.needsContinuousTick == b.needsContinuousTick;
}

} // namespace

OrganismViewModel::OrganismViewModel(QObject* parent)
    : OrganismViewModel(true, QString(), parent)
{}

OrganismViewModel::OrganismViewModel(
    bool enablePersistence,
    const QString& settingsFilePath,
    QObject* parent)
    : QObject(parent)
    , snapshot_(std::make_shared<const common::OrganismSnapshot>())
    , persistenceEnabled_(enablePersistence)
    , settingsFilePath_(settingsFilePath)
{
    qRegisterMetaType<std::shared_ptr<const common::OrganismSnapshot>>();
    qRegisterMetaType<prometheus::common::BodyArchetype>();
    if (persistenceEnabled_) {
        loadPreferences();
    }
}

void OrganismViewModel::loadPreferences() {
    const auto settings = makeSettings(settingsFilePath_);
    const QString savedArch = settings->value(QStringLiteral("ui/archetypeId"), QStringLiteral("quadruped")).toString();
    if (const auto* desc = findById(savedArch)) {
        archetypeId_      = QString::fromLatin1(desc->id);
        startupArchetype_ = desc->archetype;
    } else {
        archetypeId_      = QStringLiteral("quadruped");
        startupArchetype_ = common::BodyArchetype::Quadruped;
    }
    locomotionEnabled_ = settings->value(QStringLiteral("ui/locomotionEnabled"), true).toBool();
}

void OrganismViewModel::savePreferences() const {
    if (!persistenceEnabled_) return;
    const auto settings = makeSettings(settingsFilePath_);
    settings->setValue(QStringLiteral("ui/archetypeId"), archetypeId_);
    settings->setValue(QStringLiteral("ui/locomotionEnabled"), locomotionEnabled_);
    settings->sync();
}

void OrganismViewModel::onSnapshotPublished(
    std::shared_ptr<const common::OrganismSnapshot> snapshot)
{
    Q_ASSERT(snapshot != nullptr);

    const float currentThreat = sanitize01(snapshot->ecology.threat_pressure);
    const bool isDormant = snapshot->dormant ||
        (snapshot->state.current_behaviour == common::Behaviour::Dormant);

    if (!hasBaseline_) {
        hasBaseline_    = true;
        prevThreat_     = currentThreat;
        trailingThreat_ = currentThreat;
        animPulse_      = 0.0f;
    } else if (isDormant) {
        animPulse_      = 0.0f;
        prevThreat_     = currentThreat;
        trailingThreat_ = currentThreat;
    } else {
        animPulse_      = computeAnimPulse(currentThreat, prevThreat_, trailingThreat_);
        prevThreat_     = currentThreat;
        trailingThreat_ += 0.05f * (currentThreat - trailingThreat_);
    }

    animState_ = computeAnimState(snapshot->state.current_behaviour, snapshot->budget.tier);

    const QString snapArchId = QString::fromLatin1(findByEnum(snapshot->state.archetype).id);
    const bool archChanged = (snapArchId != archetypeId_);
    if (archChanged) {
        archetypeId_ = snapArchId;
    }

    snapshot_ = std::move(snapshot);
    emit snapshotChanged();
    if (archChanged) {
        emit archetypeChanged();
    }
}

bool OrganismViewModel::selectArchetype(const QString& id) {
    const auto* desc = findById(id);
    if (!desc) return false;
    startupArchetype_ = desc->archetype;
    if (archetypeId_ != QLatin1String(desc->id)) {
        archetypeId_ = QString::fromLatin1(desc->id);
        emit archetypeChanged();
    }
    savePreferences();
    emit archetypeRequested(desc->archetype);
    return true;
}

QString OrganismViewModel::archetypeId() const noexcept {
    return archetypeId_;
}

QString OrganismViewModel::archetypeName() const noexcept {
    if (const auto* desc = findById(archetypeId_)) {
        return QString::fromLatin1(desc->name);
    }
    return QStringLiteral("Quadruped Sentinel");
}

QVariantList OrganismViewModel::availableArchetypes() const {
    QVariantList list;
    list.reserve(static_cast<int>(kArchetypes.size()));
    for (const auto& a : kArchetypes) {
        QVariantMap m;
        m.insert(QStringLiteral("id"),      QString::fromLatin1(a.id));
        m.insert(QStringLiteral("name"),    QString::fromLatin1(a.name));
        m.insert(QStringLiteral("tagline"), QString::fromLatin1(a.tagline));
        m.insert(QStringLiteral("accent"),  QString::fromLatin1(a.accent));
        list.push_back(m);
    }
    return list;
}

void OrganismViewModel::setLocomotionEnabled(bool enabled) {
    if (locomotionEnabled_ == enabled) return;
    locomotionEnabled_ = enabled;
    savePreferences();
    emit locomotionConfigChanged();
}

void OrganismViewModel::toggleLocomotion() {
    setLocomotionEnabled(!locomotionEnabled_);
}

bool OrganismViewModel::stepLocomotion(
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
    bool interactionBlocked)
{
    LocomotionInput in{};
    in.dtSeconds          = dtSeconds;
    in.behaviour          = snapshot_->state.current_behaviour;
    in.tier               = snapshot_->budget.tier;
    in.renderMode         = snapshot_->budget.render_mode;
    in.dormant            = dormant();
    in.energy             = snapshot_->state.physiology.energy_reserve;
    in.curiosity          = snapshot_->ecology.novelty;
    in.stress             = snapshot_->state.physiology.allostatic_load;
    in.fatigue            = snapshot_->state.physiology.fatigue;
    in.hypertrophy        = snapshot_->state.morphology.hypertrophy;
    in.arousal            = snapshot_->state.physiology.arousal;
    in.locomotionEnabled  = locomotionEnabled_;
    in.dragging           = dragging;
    in.interactionBlocked = interactionBlocked;
    in.windowX            = windowX;
    in.windowY            = windowY;
    in.stageWidth         = stageWidth;
    in.stageHeight        = stageHeight;
    in.charBottomOffsetY  = charBottomOffsetY;
    in.workLeft           = workLeft;
    in.workTop            = workTop;
    in.workWidth          = workWidth;
    in.workHeight         = workHeight;

    if (QGuiApplication::instance() != nullptr) {
        const QPoint cursor = QCursor::pos();
        in.cursorX     = static_cast<float>(cursor.x());
        in.cursorY     = static_cast<float>(cursor.y());
        in.cursorValid = true;
    }

    const LocomotionOutput prev = locomotionOutput_;
    locomotionOutput_ = locomotionEngine_.step(in);
    if (!locomotionOutputsEqual(prev, locomotionOutput_)) {
        emit locomotionChanged();
    }
    return locomotionOutput_.shouldMoveWindow;
}

// ---- Getters ----

float   OrganismViewModel::energyReserve()     const noexcept { return snapshot_->state.physiology.energy_reserve; }
float   OrganismViewModel::stamina()           const noexcept { return snapshot_->state.physiology.stamina; }
float   OrganismViewModel::fatigue()           const noexcept { return snapshot_->state.physiology.fatigue; }
float   OrganismViewModel::arousal()           const noexcept { return snapshot_->state.physiology.arousal; }
float   OrganismViewModel::allostaticLoad()    const noexcept { return snapshot_->state.physiology.allostatic_load; }
float   OrganismViewModel::integrity()         const noexcept { return snapshot_->state.physiology.integrity; }
float   OrganismViewModel::hunger()            const noexcept { return snapshot_->state.physiology.hunger(); }
float   OrganismViewModel::internalStability() const noexcept { return snapshot_->state.physiology.internal_stability(); }

float   OrganismViewModel::hypertrophy()       const noexcept { return snapshot_->state.morphology.hypertrophy; }
float   OrganismViewModel::resilience()        const noexcept { return snapshot_->state.morphology.resilience; }
float   OrganismViewModel::overdriveHeat()     const noexcept { return snapshot_->morph_params.overdrive_heat; }
int     OrganismViewModel::generation()        const noexcept { return static_cast<int>(snapshot_->state.generation); }
int     OrganismViewModel::totalRebirths()     const noexcept { return static_cast<int>(snapshot_->state.total_rebirths); }
double  OrganismViewModel::ageSeconds()        const noexcept { return snapshot_->state.age_seconds; }

float   OrganismViewModel::traitMuscularity()  const noexcept { return snapshot_->state.traits.muscularity; }
float   OrganismViewModel::traitHardiness()    const noexcept { return snapshot_->state.traits.hardiness; }
float   OrganismViewModel::traitEfficiency()   const noexcept { return snapshot_->state.traits.efficiency; }
float   OrganismViewModel::traitSensitivity()  const noexcept { return snapshot_->state.traits.sensitivity; }

float   OrganismViewModel::threatPressure()       const noexcept { return snapshot_->ecology.threat_pressure; }
float   OrganismViewModel::kineticIntensity()     const noexcept { return snapshot_->ecology.kinetic_intensity; }
float   OrganismViewModel::nutrientAvailability() const noexcept { return snapshot_->ecology.nutrient_availability; }
float   OrganismViewModel::novelty()              const noexcept { return snapshot_->ecology.novelty; }
QString OrganismViewModel::activeContext()        const noexcept { return contextToString(snapshot_->ecology.active_context); }

QString OrganismViewModel::behaviour()       const noexcept { return behaviourToString(snapshot_->state.current_behaviour); }
int     OrganismViewModel::qualityTier()     const noexcept { return static_cast<int>(snapshot_->budget.tier); }
QString OrganismViewModel::renderMode()      const noexcept { return renderModeToString(snapshot_->budget.render_mode); }
int     OrganismViewModel::targetRenderHz()  const noexcept { return static_cast<int>(snapshot_->budget.target_render_hz); }
int     OrganismViewModel::activeParticles() const noexcept { return static_cast<int>(snapshot_->active_particles); }
float   OrganismViewModel::measuredSimHz()   const noexcept { return snapshot_->measured_sim_hz; }
float   OrganismViewModel::simTimeSeconds()  const noexcept { return snapshot_->sim_time_seconds; }

float   OrganismViewModel::hostCpuPct()   const noexcept { return snapshot_->observation.cpu_load.value * 100.0f; }
float   OrganismViewModel::hostRamPct()   const noexcept { return snapshot_->observation.ram_commit_ratio.value * 100.0f; }
float   OrganismViewModel::hostGpuPct()   const noexcept { return snapshot_->observation.gpu ? snapshot_->observation.gpu->engine_3d_load * 100.0f : 0.0f; }
float   OrganismViewModel::hostVramPct()  const noexcept { return snapshot_->observation.gpu ? snapshot_->observation.gpu->vram_pressure * 100.0f : 0.0f; }
bool    OrganismViewModel::hostCpuValid() const noexcept { return snapshot_->observation.cpu_load.valid; }
bool    OrganismViewModel::hostRamValid() const noexcept { return snapshot_->observation.ram_commit_ratio.valid; }
bool    OrganismViewModel::hostGpuValid() const noexcept { return snapshot_->observation.gpu.has_value(); }
float   OrganismViewModel::selfCpuPct()   const noexcept { return snapshot_->observation.self_cpu_pct.valid ? snapshot_->observation.self_cpu_pct.value : 0.0f; }
float   OrganismViewModel::selfMemoryMb() const noexcept { return snapshot_->observation.self_private_ws_mb.valid ? snapshot_->observation.self_private_ws_mb.value : 0.0f; }
bool    OrganismViewModel::isFullscreen() const noexcept { return snapshot_->observation.is_fullscreen_any; }

bool    OrganismViewModel::syntheticMode() const noexcept { return snapshot_->telemetry_source == common::TelemetrySource::Synthetic; }
bool    OrganismViewModel::dormant()       const noexcept { return snapshot_->dormant || snapshot_->state.current_behaviour == common::Behaviour::Dormant; }
bool    OrganismViewModel::stealth()       const noexcept { return snapshot_->stealth || snapshot_->budget.render_mode == common::RenderMode::Stealth; }
bool    OrganismViewModel::cornerBadge()   const noexcept { return snapshot_->budget.render_mode == common::RenderMode::CornerBadge; }

QString OrganismViewModel::animState()      const noexcept { return animState_; }
float   OrganismViewModel::animPulse()      const noexcept { return animPulse_; }
QString OrganismViewModel::locomotionMode() const noexcept { return QString::fromLatin1(locomotionModeToString(locomotionOutput_.mode)); }

} // namespace prometheus::ui
