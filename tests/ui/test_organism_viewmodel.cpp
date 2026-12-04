#include "gtest/gtest.h"
#include "prometheus/ui/OrganismViewModel.hpp"
#include "prometheus/common/OrganismSnapshot.hpp"
#include <QSignalSpy>
#include <QTemporaryDir>
#include <memory>

using prometheus::common::Behaviour;
using prometheus::common::BodyArchetype;
using prometheus::common::OrganismSnapshot;
using prometheus::common::QualityTier;
using prometheus::common::RenderMode;
using prometheus::ui::OrganismViewModel;

static std::shared_ptr<const OrganismSnapshot> makeSnapshot(
    Behaviour behaviour,
    QualityTier tier,
    RenderMode renderMode = RenderMode::Full,
    float threat = 0.2f)
{
    auto snap = std::make_shared<OrganismSnapshot>();
    snap->state.current_behaviour   = behaviour;
    snap->budget.tier               = tier;
    snap->budget.render_mode        = renderMode;
    snap->ecology.threat_pressure   = threat;
    snap->dormant                   = (behaviour == Behaviour::Dormant);
    snap->stealth                   = (renderMode == RenderMode::Stealth);
    return snap;
}

TEST(OrganismViewModelTest, MapsAllV2BehavioursAndRenderModes) {
    OrganismViewModel vm(false, QString());
    EXPECT_EQ(vm.animState(), QStringLiteral("idle"));

    vm.onSnapshotPublished(makeSnapshot(Behaviour::Overdrive, QualityTier::Tier4_Optimal, RenderMode::Stealth));
    EXPECT_EQ(vm.behaviour(), QStringLiteral("Overdrive"));
    EXPECT_EQ(vm.animState(), QStringLiteral("overdrive"));
    EXPECT_TRUE(vm.stealth());
    EXPECT_EQ(vm.renderMode(), QStringLiteral("Stealth"));

    vm.onSnapshotPublished(makeSnapshot(Behaviour::Foraging, QualityTier::Tier3_Nominal, RenderMode::CornerBadge));
    EXPECT_EQ(vm.behaviour(), QStringLiteral("Foraging"));
    EXPECT_EQ(vm.animState(), QStringLiteral("forage"));
    EXPECT_TRUE(vm.cornerBadge());

    vm.onSnapshotPublished(makeSnapshot(Behaviour::Recovering, QualityTier::Tier1_Critical));
    EXPECT_EQ(vm.animState(), QStringLiteral("rest_deep"));
}

TEST(OrganismViewModelTest, ThreatSpikeProducesBoundedPulseAndDormantSuppresses) {
    OrganismViewModel vm(false, QString());
    vm.onSnapshotPublished(makeSnapshot(Behaviour::Idle, QualityTier::Tier3_Nominal, RenderMode::Full, 0.1f));
    EXPECT_FLOAT_EQ(vm.animPulse(), 0.0f);

    vm.onSnapshotPublished(makeSnapshot(Behaviour::Stressed, QualityTier::Tier1_Critical, RenderMode::Reduced, 0.8f));
    EXPECT_GT(vm.animPulse(), 0.5f);
    EXPECT_LE(vm.animPulse(), 1.0f);

    vm.onSnapshotPublished(makeSnapshot(Behaviour::Dormant, QualityTier::Tier0_Dormant, RenderMode::DormantFrozen, 0.9f));
    EXPECT_FLOAT_EQ(vm.animPulse(), 0.0f);
    EXPECT_TRUE(vm.dormant());
}

TEST(OrganismViewModelTest, ArchetypeSelectionPersistsAcrossRestart) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString ini = dir.filePath(QStringLiteral("ui_v2.ini"));

    {
        OrganismViewModel vm(true, ini);
        QSignalSpy reqSpy(&vm, &OrganismViewModel::archetypeRequested);
        EXPECT_TRUE(vm.selectArchetype(QStringLiteral("symbiont")));
        EXPECT_EQ(vm.archetypeId(), QStringLiteral("symbiont"));
        EXPECT_EQ(reqSpy.count(), 1);
        EXPECT_FALSE(vm.selectArchetype(QStringLiteral("invalid-skin")));
    }

    {
        OrganismViewModel reloaded(true, ini);
        EXPECT_EQ(reloaded.archetypeId(), QStringLiteral("symbiont"));
        EXPECT_EQ(reloaded.startupArchetype(), BodyArchetype::SymbiontCore);
    }
}
