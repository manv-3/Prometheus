#pragma once

#include "prometheus/common/OrganismState.hpp"
#include <array>
#include <cstdint>

namespace prometheus::body {

struct RigColor {
    float r{1.0f}, g{1.0f}, b{1.0f}, a{1.0f};
};

struct RigVertex {
    float x{0.0f}, y{0.0f};
    float r{1.0f}, g{1.0f}, b{1.0f}, a{1.0f};
};

/**
 * @brief Fixed-capacity procedural triangle mesh for the organism body.
 *        Zero heap allocation per frame; lives in [-1, 1] normalized space.
 */
struct RigMesh {
    static constexpr uint32_t kMaxVertices = 2048;
    static constexpr uint32_t kMaxIndices  = 6144;

    std::array<RigVertex, kMaxVertices> vertices{};
    std::array<uint16_t, kMaxIndices>   indices{};
    uint32_t vertexCount{0};
    uint32_t indexCount{0};

    void clear() noexcept {
        vertexCount = 0;
        indexCount  = 0;
    }
};

struct RigAnimInput {
    uint8_t tessellationLod{2};  // 0=minimal, 1=reduced, 2=smooth
    bool    enableVascularGlow{true};
    float   animTimeSec{0.0f};
    float   walkPhase{0.0f};
    float   walkIntensity{0.0f};
    int     facingDir{1};        // +1 right, -1 left
    float   gazeX{0.0f};         // [-1, 1]
};

/**
 * @brief Pure C++20 parametric anatomical mesh generator for all 3 genesis
 *        archetypes (Quadruped, Biped, SymbiontCore).
 */
class MorphologyRig {
public:
    static void buildMesh(
        const common::MorphologyParams& params,
        const RigAnimInput& anim,
        RigMesh& outMesh) noexcept;
};

} // namespace prometheus::body
