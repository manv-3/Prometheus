#include "gtest/gtest.h"
#include "prometheus/body/MorphologyRig.hpp"
#include "prometheus/body/ParticleSystem.hpp"
#include "prometheus/common/ComputeBudget.hpp"
#include <cmath>

using prometheus::body::kMaxParticles;
using prometheus::body::MorphologyRig;
using prometheus::body::ParticleSystem;
using prometheus::body::RigAnimInput;
using prometheus::body::RigMesh;
using prometheus::common::Behaviour;
using prometheus::common::BodyArchetype;
using prometheus::common::ComputeBudget;
using prometheus::common::MorphologyParams;
using prometheus::common::QualityTier;
using prometheus::common::RenderMode;

static ComputeBudget makeBudget(uint32_t particles, bool complex = false) {
    ComputeBudget b;
    b.tier = QualityTier::Tier3_Nominal;
    b.max_particles = particles;
    b.target_sim_hz = 20;
    b.target_render_hz = 20;
    b.enable_complex_physics = complex;
    return b;
}

TEST(ParticleSystemTest, CapacityNeverExceeded) {
    ParticleSystem ps;
    EXPECT_EQ(ps.capacity(), kMaxParticles);
    for (uint32_t i = 0; i < kMaxParticles; ++i) {
        EXPECT_NE(ps.activate(), nullptr);
    }
    EXPECT_EQ(ps.activate(), nullptr);
    EXPECT_EQ(ps.activeCount(), kMaxParticles);
}

TEST(ParticleSystemTest, DeactivateSwapsWithLastAndTrimRespectsBudget) {
    ParticleSystem ps;
    auto* p0 = ps.activate();
    auto* p1 = ps.activate();
    auto* p2 = ps.activate();
    ASSERT_NE(p0, nullptr);
    ASSERT_NE(p1, nullptr);
    ASSERT_NE(p2, nullptr);
    p2->x = 77.0f;

    ps.deactivate(0);
    EXPECT_EQ(ps.activeCount(), 2u);
    EXPECT_FLOAT_EQ(ps.data()[0].x, 77.0f);

    ps.update(makeBudget(1), 0.016f);
    EXPECT_LE(ps.activeCount(), 1u);
}

TEST(ParticleSystemTest, EcologicalUpdateEmitsWithinBudgetAndClearsInStealth) {
    ParticleSystem ps;
    auto b = makeBudget(80, true);
    for (int i = 0; i < 40; ++i) {
        ps.updateEcological(b, Behaviour::Overdrive, 0.9f, 0.05f);
        EXPECT_LE(ps.activeCount(), 80u);
    }
    EXPECT_GT(ps.activeCount(), 10u);

    // Stealth immediately drops active particles to zero
    b.render_mode = RenderMode::Stealth;
    b.max_particles = 0;
    ps.updateEcological(b, Behaviour::Overdrive, 0.9f, 0.05f);
    EXPECT_EQ(ps.activeCount(), 0u);
}

TEST(MorphologyRigTest, GeneratesValidBoundedGeometryAcrossAllArchetypesAndLods) {
    RigMesh mesh;
    for (auto arch : {BodyArchetype::Quadruped, BodyArchetype::Biped, BodyArchetype::SymbiontCore}) {
        for (uint8_t lod : {uint8_t{0}, uint8_t{1}, uint8_t{2}}) {
            MorphologyParams params;
            params.archetype       = arch;
            params.behaviour       = Behaviour::Overdrive;
            params.torso_mass      = 0.85f;
            params.shoulder_flare  = 0.90f;
            params.ridge_extension = 0.95f;
            params.armour_density  = 0.75f;
            params.overdrive_heat  = 1.0f;

            RigAnimInput anim;
            anim.tessellationLod = lod;
            anim.animTimeSec     = 1.5f;
            anim.walkPhase       = 1.2f;
            anim.walkIntensity   = 0.8f;

            MorphologyRig::buildMesh(params, anim, mesh);
            EXPECT_GT(mesh.vertexCount, 12u);
            EXPECT_GT(mesh.indexCount, 12u);
            EXPECT_LE(mesh.vertexCount, RigMesh::kMaxVertices);
            EXPECT_LE(mesh.indexCount, RigMesh::kMaxIndices);
            EXPECT_EQ(mesh.indexCount % 3u, 0u);

            for (uint32_t i = 0; i < mesh.vertexCount; ++i) {
                EXPECT_TRUE(std::isfinite(mesh.vertices[i].x));
                EXPECT_TRUE(std::isfinite(mesh.vertices[i].y));
            }
            for (uint32_t i = 0; i < mesh.indexCount; ++i) {
                EXPECT_LT(mesh.indices[i], mesh.vertexCount);
            }
        }
    }
}
