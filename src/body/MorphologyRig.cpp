#include "prometheus/body/MorphologyRig.hpp"
#include <algorithm>
#include <cmath>

namespace prometheus::body {

namespace {

constexpr float kPi = 3.14159265359f;

float clamp01(float v) noexcept {
    return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
}

float lerpf(float a, float b, float t) noexcept {
    return a + (b - a) * std::clamp(t, 0.0f, 1.0f);
}

RigColor lerpColor(const RigColor& a, const RigColor& b, float t) noexcept {
    const float u = std::clamp(t, 0.0f, 1.0f);
    return {
        lerpf(a.r, b.r, u),
        lerpf(a.g, b.g, u),
        lerpf(a.b, b.b, u),
        lerpf(a.a, b.a, u)
    };
}

RigColor desaturateColor(const RigColor& c, float amount) noexcept {
    const float lum = 0.299f * c.r + 0.587f * c.g + 0.114f * c.b;
    return lerpColor(c, {lum * 0.85f, lum * 0.88f, lum * 0.92f, c.a}, amount);
}

struct Palette {
    RigColor core;
    RigColor aura;
    RigColor hull;
    RigColor muscle;
    RigColor armour;
    RigColor eye;
    RigColor pupil;
};

Palette resolvePalette(const common::MorphologyParams& p) noexcept {
    Palette pal{};
    // Baseline serene bioluminescent organism
    pal.core   = {0.16f, 0.92f, 0.72f, 0.95f};
    pal.aura   = {0.16f, 0.92f, 0.72f, 0.25f};
    pal.hull   = {0.13f, 0.20f, 0.29f, 0.96f};
    pal.muscle = {0.20f, 0.34f, 0.44f, 0.96f};
    pal.armour = {0.08f, 0.12f, 0.18f, 0.98f};
    pal.eye    = {0.42f, 0.95f, 1.00f, 1.00f};
    pal.pupil  = {0.03f, 0.08f, 0.12f, 1.00f};

    switch (p.behaviour) {
        case common::Behaviour::Foraging:
            pal.core   = {0.22f, 0.95f, 0.56f, 0.95f};
            pal.aura   = {0.22f, 0.95f, 0.56f, 0.28f};
            pal.eye    = {0.55f, 1.00f, 0.72f, 1.00f};
            break;
        case common::Behaviour::Observing:
            pal.core   = {0.65f, 0.42f, 1.00f, 0.95f};
            pal.aura   = {0.65f, 0.42f, 1.00f, 0.28f};
            pal.eye    = {0.82f, 0.68f, 1.00f, 1.00f};
            break;
        case common::Behaviour::Exploring:
            pal.core   = {0.24f, 0.74f, 1.00f, 0.96f};
            pal.aura   = {0.24f, 0.74f, 1.00f, 0.30f};
            pal.muscle = {0.22f, 0.40f, 0.54f, 0.96f};
            pal.eye    = {1.00f, 0.85f, 0.40f, 1.00f};
            break;
        case common::Behaviour::Recovering:
            pal.core   = {0.20f, 0.80f, 0.78f, 0.85f};
            pal.aura   = {0.20f, 0.80f, 0.78f, 0.20f};
            pal.eye    = {0.95f, 0.82f, 0.45f, 0.90f};
            break;
        case common::Behaviour::Stressed:
            pal.core   = {1.00f, 0.38f, 0.12f, 0.96f};
            pal.aura   = {1.00f, 0.25f, 0.08f, 0.35f};
            pal.hull   = {0.24f, 0.14f, 0.16f, 0.98f};
            pal.muscle = {0.34f, 0.18f, 0.20f, 0.98f};
            pal.eye    = {1.00f, 0.55f, 0.18f, 1.00f};
            break;
        case common::Behaviour::Overdrive:
            pal.core   = {1.00f, 0.20f, 0.32f, 1.00f};
            pal.aura   = {1.00f, 0.25f, 0.15f, 0.44f};
            pal.hull   = {0.18f, 0.10f, 0.17f, 0.99f};
            pal.muscle = {0.42f, 0.14f, 0.24f, 0.99f};
            pal.armour = {0.09f, 0.07f, 0.12f, 1.00f};
            pal.eye    = {1.00f, 0.88f, 0.28f, 1.00f};
            break;
        case common::Behaviour::Dormant:
            pal.core   = {0.45f, 0.48f, 0.52f, 0.45f};
            pal.aura   = {0.40f, 0.42f, 0.45f, 0.06f};
            break;
        default:
            break;
    }

    // Blend lingering post-Overdrive plasma heat smoothly
    if (p.overdrive_heat > 0.02f && p.behaviour != common::Behaviour::Overdrive &&
        p.behaviour != common::Behaviour::Dormant) {
        const float h = clamp01(p.overdrive_heat);
        pal.core   = lerpColor(pal.core,   {1.00f, 0.26f, 0.22f, 0.98f}, h * 0.85f);
        pal.aura   = lerpColor(pal.aura,   {1.00f, 0.32f, 0.14f, 0.36f}, h * 0.85f);
        pal.muscle = lerpColor(pal.muscle, {0.38f, 0.16f, 0.24f, 0.98f}, h * 0.65f);
    }

    // Thick resilience darkens & hardens chitinous plates
    const float armourDarken = clamp01(p.armour_density) * 0.45f;
    pal.armour = lerpColor(pal.armour, {0.05f, 0.06f, 0.09f, 1.00f}, armourDarken);

    // Desaturation under Dormant or low integrity
    if (p.desaturation > 0.01f) {
        const float d = clamp01(p.desaturation);
        pal.core   = desaturateColor(pal.core, d);
        pal.aura   = desaturateColor(pal.aura, d);
        pal.hull   = desaturateColor(pal.hull, d);
        pal.muscle = desaturateColor(pal.muscle, d);
        pal.armour = desaturateColor(pal.armour, d);
        pal.eye    = desaturateColor(pal.eye, d);
    }
    return pal;
}

class MeshBuilder {
public:
    explicit MeshBuilder(RigMesh& mesh, int facingDir, float dx, float dy) noexcept
        : mesh_(mesh)
        , flipX_(facingDir < 0 ? -1.0f : 1.0f)
        , ox_(dx)
        , oy_(dy)
    {}

    uint16_t pushVertex(float x, float y, const RigColor& c) noexcept {
        if (mesh_.vertexCount >= RigMesh::kMaxVertices) return 0;
        const uint16_t idx = static_cast<uint16_t>(mesh_.vertexCount++);
        mesh_.vertices[idx] = RigVertex{
            x * flipX_ + ox_,
            y + oy_,
            c.r, c.g, c.b, c.a
        };
        return idx;
    }

    void addTriangle(uint16_t a, uint16_t b, uint16_t c) noexcept {
        if (mesh_.indexCount + 3 > RigMesh::kMaxIndices) return;
        if (a >= mesh_.vertexCount || b >= mesh_.vertexCount || c >= mesh_.vertexCount) return;
        mesh_.indices[mesh_.indexCount++] = a;
        mesh_.indices[mesh_.indexCount++] = b;
        mesh_.indices[mesh_.indexCount++] = c;
    }

    void addQuad(float x0, float y0, float x1, float y1,
                 float x2, float y2, float x3, float y3,
                 const RigColor& c) noexcept {
        if (mesh_.vertexCount + 4 > RigMesh::kMaxVertices ||
            mesh_.indexCount + 6 > RigMesh::kMaxIndices) return;
        const uint16_t v0 = pushVertex(x0, y0, c);
        const uint16_t v1 = pushVertex(x1, y1, c);
        const uint16_t v2 = pushVertex(x2, y2, c);
        const uint16_t v3 = pushVertex(x3, y3, c);
        addTriangle(v0, v1, v2);
        addTriangle(v0, v2, v3);
    }

    void addDisc(float cx, float cy, float rx, float ry, int segs,
                 const RigColor& centerCol, const RigColor& edgeCol) noexcept {
        segs = std::clamp(segs, 5, 32);
        if (mesh_.vertexCount + static_cast<uint32_t>(segs + 1) > RigMesh::kMaxVertices ||
            mesh_.indexCount + static_cast<uint32_t>(segs * 3) > RigMesh::kMaxIndices) return;

        const uint16_t center = pushVertex(cx, cy, centerCol);
        const uint16_t first = static_cast<uint16_t>(mesh_.vertexCount);
        for (int i = 0; i < segs; ++i) {
            const float a = (static_cast<float>(i) / static_cast<float>(segs)) * (2.0f * kPi);
            pushVertex(cx + std::cos(a) * rx, cy + std::sin(a) * ry, edgeCol);
        }
        for (int i = 0; i < segs; ++i) {
            const uint16_t a = static_cast<uint16_t>(first + i);
            const uint16_t b = static_cast<uint16_t>(first + ((i + 1) % segs));
            addTriangle(center, a, b);
        }
    }

    void addCapsule(float x0, float y0, float x1, float y1,
                    float r0, float r1, const RigColor& col, int capSegs = 4) noexcept {
        const float dx = x1 - x0;
        const float dy = y1 - y0;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len < 1e-4f) {
            addDisc(x0, y0, r0, r0, std::max(6, capSegs * 2), col, col);
            return;
        }
        const float nx = -dy / len;
        const float ny =  dx / len;
        addQuad(x0 + nx * r0, y0 + ny * r0,
                x1 + nx * r1, y1 + ny * r1,
                x1 - nx * r1, y1 - ny * r1,
                x0 - nx * r0, y0 - ny * r0,
                col);
        if (capSegs >= 3) {
            addDisc(x0, y0, r0, r0, capSegs * 2, col, col);
            addDisc(x1, y1, r1, r1, capSegs * 2, col, col);
        }
    }

    void addSpike(float bx, float by, float angleRad, float length, float halfBase,
                  const RigColor& baseCol, const RigColor& tipCol) noexcept {
        if (mesh_.vertexCount + 3 > RigMesh::kMaxVertices ||
            mesh_.indexCount + 3 > RigMesh::kMaxIndices) return;
        const float ux = std::cos(angleRad);
        const float uy = std::sin(angleRad);
        const float px = -uy;
        const float py =  ux;
        const uint16_t vL = pushVertex(bx + px * halfBase, by + py * halfBase, baseCol);
        const uint16_t vR = pushVertex(bx - px * halfBase, by - py * halfBase, baseCol);
        const uint16_t vT = pushVertex(bx + ux * length,   by + uy * length,   tipCol);
        addTriangle(vL, vR, vT);
    }

    void addArcPlate(float cx, float cy, float rx, float ry,
                     float startRad, float endRad, float thickness,
                     int segs, const RigColor& col) noexcept {
        segs = std::clamp(segs, 2, 20);
        if (mesh_.vertexCount + static_cast<uint32_t>((segs + 1) * 2) > RigMesh::kMaxVertices ||
            mesh_.indexCount + static_cast<uint32_t>(segs * 6) > RigMesh::kMaxIndices) return;

        const uint16_t base = static_cast<uint16_t>(mesh_.vertexCount);
        for (int i = 0; i <= segs; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(segs);
            const float a = lerpf(startRad, endRad, u);
            const float ca = std::cos(a);
            const float sa = std::sin(a);
            pushVertex(cx + ca * (rx - thickness * 0.5f), cy + sa * (ry - thickness * 0.5f), col);
            pushVertex(cx + ca * (rx + thickness * 0.5f), cy + sa * (ry + thickness * 0.5f), col);
        }
        for (int i = 0; i < segs; ++i) {
            const uint16_t i0 = static_cast<uint16_t>(base + i * 2);
            const uint16_t o0 = static_cast<uint16_t>(i0 + 1);
            const uint16_t i1 = static_cast<uint16_t>(i0 + 2);
            const uint16_t o1 = static_cast<uint16_t>(i0 + 3);
            addTriangle(i0, o0, o1);
            addTriangle(i0, o1, i1);
        }
    }

private:
    RigMesh& mesh_;
    float    flipX_;
    float    ox_, oy_;
};

void drawEye(MeshBuilder& mb,
             float ex, float ey, float rx, float ry,
             const common::MorphologyParams& p, const Palette& pal,
             int segs, float gazeOffset) noexcept
{
    // Eyelid constriction from eye_slant (-1 sleepy droop, +1 fierce Overdrive slit)
    const float openScale = (p.behaviour == common::Behaviour::Dormant)
        ? 0.14f
        : std::clamp(0.88f - 0.35f * std::max(0.0f, p.eye_slant) - 0.35f * std::max(0.0f, -p.eye_slant),
                     0.22f, 1.0f);

    mb.addDisc(ex, ey, rx, ry * openScale, segs, pal.eye, pal.eye);

    if (p.behaviour != common::Behaviour::Dormant) {
        const float pupilW = rx * lerpf(0.28f, 0.62f, p.eye_dilation);
        const float pupilH = ry * openScale * lerpf(0.55f, 0.85f, p.eye_dilation);
        mb.addDisc(ex + gazeOffset * rx * 0.35f, ey, pupilW, pupilH, std::max(5, segs - 2), pal.pupil, pal.pupil);
    }

    // Brow armour slash for angry/fierce Overdrive or Stressed focus
    if (p.eye_slant > 0.15f) {
        const float browTilt = p.eye_slant * 0.045f;
        mb.addCapsule(ex - rx * 1.15f, ey - ry * openScale - browTilt,
                      ex + rx * 1.15f, ey - ry * openScale + browTilt * 0.4f,
                      0.018f + 0.014f * p.armour_density,
                      0.014f + 0.012f * p.armour_density,
                      pal.armour, 3);
    }
}

void buildQuadruped(MeshBuilder& mb,
                    const common::MorphologyParams& p,
                    const RigAnimInput& anim,
                    const Palette& pal,
                    float pulse) noexcept
{
    const int discSegs = (anim.tessellationLod == 2) ? 14 : (anim.tessellationLod == 1 ? 10 : 6);
    const float mass   = clamp01(p.torso_mass);
    const float flare  = clamp01(p.shoulder_flare);
    const float ridge  = clamp01(p.ridge_extension);
    const float armour = clamp01(p.armour_density);

    const float crouchY = 0.08f * std::max(0.0f, p.spine_hunch) + 0.10f * std::max(0.0f, -p.spine_hunch);
    const float breathY = 0.018f * pulse;

    const float rearX = -0.26f - 0.06f * mass;
    const float rearY =  0.04f + crouchY * 0.6f + breathY * 0.4f;
    const float chestX = 0.16f + 0.06f * flare;
    const float chestY = -0.02f + crouchY + breathY;

    const float stride = anim.walkIntensity;
    const float legPhaseA = std::sin(anim.walkPhase) * 0.16f * stride;
    const float legPhaseB = std::sin(anim.walkPhase + kPi) * 0.16f * stride;
    const float liftA     = std::max(0.0f, -std::cos(anim.walkPhase)) * 0.08f * stride;
    const float liftB     = std::max(0.0f, -std::cos(anim.walkPhase + kPi)) * 0.08f * stride;
    const float limbR     = lerpf(0.045f, 0.088f, mass);

    // 1. Soft radial core aura
    if (anim.enableVascularGlow && anim.tessellationLod >= 1) {
        mb.addDisc(0.0f, chestY,
                   0.52f + 0.12f * pulse + 0.15f * flare,
                   0.42f + 0.10f * pulse,
                   discSegs, pal.aura, {pal.aura.r, pal.aura.g, pal.aura.b, 0.0f});
    }

    // 2. Counterbalance articulated tail
    {
        const float tailWag = std::sin(anim.animTimeSec * (1.8f + 2.5f * p.overdrive_heat)) * 0.10f;
        const float tailUp  = (p.behaviour == common::Behaviour::Overdrive) ? -0.32f :
                              (p.spine_hunch < -0.2f ? 0.12f : -0.14f);
        const float tx1 = rearX - 0.20f;
        const float ty1 = rearY + tailUp * 0.5f + tailWag * 0.4f;
        const float tx2 = rearX - 0.38f;
        const float ty2 = rearY + tailUp + tailWag;
        mb.addCapsule(rearX, rearY, tx1, ty1, limbR * 0.85f, limbR * 0.55f, pal.hull, 3);
        mb.addCapsule(tx1, ty1, tx2, ty2, limbR * 0.55f, limbR * 0.25f, pal.muscle, 3);
    }

    // 3. Far legs (darker shade)
    const RigColor farCol = lerpColor(pal.hull, pal.armour, 0.45f);
    mb.addCapsule(rearX + 0.02f, rearY, rearX + legPhaseB, 0.48f - liftB, limbR * 0.90f, limbR * 0.55f, farCol, 3);
    mb.addCapsule(chestX - 0.02f, chestY, chestX + legPhaseA, 0.48f - liftA, limbR * 0.95f, limbR * 0.55f, farCol, 3);

    // 4. Muscular spine & thorax hull
    const float rearR  = lerpf(0.14f, 0.23f, mass);
    const float chestR = lerpf(0.17f, 0.30f, 0.55f * mass + 0.45f * flare);
    mb.addCapsule(rearX, rearY, chestX, chestY, rearR, chestR, pal.hull, 4);
    mb.addDisc(chestX, chestY - 0.02f, chestR * 1.04f, chestR * 0.92f, discSegs, pal.muscle, pal.hull);

    // 5. Dorsal armour plates & Overdrive spikes
    if (armour > 0.12f) {
        mb.addArcPlate(0.0f, rearY - 0.02f, 0.30f + 0.08f * mass, rearR + 0.05f,
                       -kPi * 0.85f, -kPi * 0.15f, 0.03f + 0.05f * armour, 6, pal.armour);
    }
    const int spikeCount = (anim.tessellationLod == 0) ? 2 : 4;
    if (ridge > 0.08f) {
        for (int i = 0; i < spikeCount; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(spikeCount);
            const float sx = lerpf(chestX + 0.02f, rearX - 0.02f, u);
            const float sy = lerpf(chestY - chestR * 0.82f, rearY - rearR * 0.78f, u);
            const float len = (0.09f + 0.18f * ridge) * (1.0f - 0.35f * u);
            mb.addSpike(sx, sy, -kPi * 0.65f - 0.20f * u, len, 0.045f + 0.02f * mass, pal.armour, pal.core);
        }
    }

    // 6. Glowing bio-core chamber inside thorax
    mb.addDisc(chestX - 0.05f, chestY + 0.02f,
               0.07f + 0.04f * mass + 0.025f * pulse,
               0.07f + 0.04f * mass + 0.025f * pulse,
               discSegs, pal.core, {pal.core.r, pal.core.g, pal.core.b, 0.15f});

    // 7. Near muscular shoulder & stride legs
    mb.addDisc(chestX + 0.02f, chestY + 0.02f,
               0.11f + 0.10f * flare, 0.11f + 0.08f * flare,
               std::max(6, discSegs - 2), pal.muscle, pal.armour);
    mb.addCapsule(rearX - 0.02f, rearY + 0.02f, rearX - 0.03f + legPhaseA, 0.50f - liftA,
                  limbR, limbR * 0.60f, pal.muscle, 3);
    mb.addCapsule(chestX + 0.02f, chestY + 0.04f, chestX + 0.03f + legPhaseB, 0.50f - liftB,
                  limbR * 1.05f, limbR * 0.60f, pal.muscle, 3);

    // 8. Sculpted Head & Ocular Rig
    const float headX = chestX + 0.24f + 0.04f * std::max(0.0f, p.spine_hunch);
    const float headY = chestY - 0.14f + 0.08f * std::max(0.0f, -p.spine_hunch) + 0.04f * std::max(0.0f, p.spine_hunch);
    const float headR = 0.14f + 0.04f * mass;
    mb.addDisc(headX, headY, headR * 1.18f, headR * 0.92f, discSegs, pal.hull, pal.armour);
    // Cranial horn/ear crest
    mb.addSpike(headX - 0.04f, headY - headR * 0.72f, -kPi * 0.68f,
                0.11f + 0.12f * ridge, 0.048f, pal.armour, pal.core);

    drawEye(mb, headX + 0.045f, headY - 0.01f, 0.052f, 0.044f, p, pal, std::max(6, discSegs - 2), anim.gazeX);
}

void buildBiped(MeshBuilder& mb,
                const common::MorphologyParams& p,
                const RigAnimInput& anim,
                const Palette& pal,
                float pulse) noexcept
{
    const int discSegs = (anim.tessellationLod == 2) ? 14 : (anim.tessellationLod == 1 ? 10 : 6);
    const float mass   = clamp01(p.torso_mass);
    const float flare  = clamp01(p.shoulder_flare);
    const float ridge  = clamp01(p.ridge_extension);
    const float armour = clamp01(p.armour_density);

    const float stride = anim.walkIntensity;
    const float swingA = std::sin(anim.walkPhase) * 0.18f * stride;
    const float swingB = std::sin(anim.walkPhase + kPi) * 0.18f * stride;
    const float liftA  = std::max(0.0f, -std::cos(anim.walkPhase)) * 0.08f * stride;
    const float liftB  = std::max(0.0f, -std::cos(anim.walkPhase + kPi)) * 0.08f * stride;

    const float leanX = 0.07f * std::max(0.0f, p.spine_hunch) - 0.04f * std::max(0.0f, -p.spine_hunch);
    const float dropY = 0.06f * std::abs(p.spine_hunch) + 0.02f * pulse;

    const float hipY   = 0.14f + dropY;
    const float chestX = leanX;
    const float chestY = -0.14f + dropY;

    // 1. Aura
    if (anim.enableVascularGlow && anim.tessellationLod >= 1) {
        mb.addDisc(chestX, chestY,
                   0.44f + 0.16f * flare + 0.10f * pulse,
                   0.52f + 0.10f * pulse,
                   discSegs, pal.aura, {pal.aura.r, pal.aura.g, pal.aura.b, 0.0f});
    }

    const float limbR = lerpf(0.048f, 0.090f, mass);
    const RigColor farCol = lerpColor(pal.hull, pal.armour, 0.45f);

    // 2. Far leg & arm
    mb.addCapsule(0.04f, hipY, 0.06f + swingB, 0.56f - liftB, limbR, limbR * 0.65f, farCol, 3);
    mb.addCapsule(chestX + 0.14f + 0.10f * flare, chestY + 0.02f,
                  chestX + 0.22f + 0.14f * flare + swingA, chestY + 0.28f - 0.10f * p.overdrive_heat,
                  limbR * 0.85f, limbR * 0.55f, farCol, 3);

    // 3. Muscular V-torso hull
    const float waistW    = lerpf(0.11f, 0.18f, mass);
    const float shoulderW = lerpf(0.18f, 0.36f, 0.45f * mass + 0.55f * flare);
    mb.addQuad(chestX - shoulderW, chestY - 0.04f,
               chestX + shoulderW, chestY - 0.04f,
               waistW, hipY + 0.04f,
              -waistW, hipY + 0.04f,
               pal.hull);
    mb.addDisc(chestX, chestY, shoulderW * 0.96f, 0.17f + 0.05f * mass, discSegs, pal.muscle, pal.hull);

    // 4. Shoulder pauldrons & dorsal plasma crests
    const float paultR = 0.09f + 0.09f * flare;
    mb.addDisc(chestX - shoulderW * 0.90f, chestY - 0.04f, paultR, paultR * 0.85f, std::max(6, discSegs - 2), pal.armour, pal.muscle);
    mb.addDisc(chestX + shoulderW * 0.90f, chestY - 0.04f, paultR, paultR * 0.85f, std::max(6, discSegs - 2), pal.armour, pal.muscle);

    if (ridge > 0.08f) {
        const float crestLen = 0.12f + 0.20f * ridge;
        mb.addSpike(chestX - shoulderW * 0.80f, chestY - 0.10f, -kPi * 0.72f, crestLen, 0.05f, pal.armour, pal.core);
        mb.addSpike(chestX + shoulderW * 0.80f, chestY - 0.10f, -kPi * 0.28f, crestLen, 0.05f, pal.armour, pal.core);
    }
    if (armour > 0.15f) {
        mb.addArcPlate(chestX, chestY + 0.04f, shoulderW * 0.75f, 0.15f,
                       0.2f, kPi - 0.2f, 0.025f + 0.035f * armour, 6, pal.armour);
    }

    // 5. Sternum Reactor Core
    mb.addDisc(chestX + 0.02f, chestY + 0.02f,
               0.07f + 0.035f * mass + 0.025f * pulse,
               0.07f + 0.035f * mass + 0.025f * pulse,
               discSegs, pal.core, {pal.core.r, pal.core.g, pal.core.b, 0.18f});

    // 6. Near leg & muscular arm
    mb.addCapsule(-0.05f, hipY, -0.04f + swingA, 0.56f - liftA, limbR * 1.05f, limbR * 0.65f, pal.muscle, 3);
    mb.addCapsule(chestX - shoulderW * 0.88f, chestY + 0.02f,
                  chestX - shoulderW * 0.92f + swingB, chestY + 0.30f - 0.12f * p.overdrive_heat,
                  limbR * 0.95f, limbR * 0.55f, pal.muscle, 3);

    // 7. Sentinel Head & Ocular Visor
    const float headX = chestX + 0.04f;
    const float headY = chestY - 0.26f;
    mb.addDisc(headX, headY, 0.13f + 0.03f * mass, 0.14f + 0.02f * mass, discSegs, pal.hull, pal.armour);
    drawEye(mb, headX + 0.04f, headY - 0.01f, 0.060f, 0.040f, p, pal, std::max(6, discSegs - 2), anim.gazeX);
}

void buildSymbiontCore(MeshBuilder& mb,
                       const common::MorphologyParams& p,
                       const RigAnimInput& anim,
                       const Palette& pal,
                       float pulse) noexcept
{
    const int discSegs = (anim.tessellationLod == 2) ? 18 : (anim.tessellationLod == 1 ? 12 : 7);
    const float mass   = clamp01(p.torso_mass);
    const float flare  = clamp01(p.shoulder_flare);
    const float ridge  = clamp01(p.ridge_extension);
    const float armour = clamp01(p.armour_density);

    const float hoverY = std::sin(anim.animTimeSec * 2.0f) * 0.04f + 0.06f * std::max(0.0f, -p.spine_hunch);

    // 1. Wide bioluminescent aura
    if (anim.enableVascularGlow && anim.tessellationLod >= 1) {
        mb.addDisc(0.0f, hoverY,
                   0.55f + 0.15f * flare + 0.12f * pulse,
                   0.55f + 0.15f * flare + 0.12f * pulse,
                   discSegs, pal.aura, {pal.aura.r, pal.aura.g, pal.aura.b, 0.0f});
    }

    // 2. Undulating harmonic tendrils underneath
    const int tendrilCount = (anim.tessellationLod == 0) ? 2 : 4;
    const float tendrilR = lerpf(0.024f, 0.052f, mass);
    for (int i = 0; i < tendrilCount; ++i) {
        const float spread = (static_cast<float>(i) - (tendrilCount - 1) * 0.5f) * 0.14f;
        const float wave = std::sin(anim.animTimeSec * (2.2f + 2.0f * p.overdrive_heat) + static_cast<float>(i) * 1.4f) * 0.08f;
        const float mx = spread * 1.3f + wave * 0.5f;
        const float my = hoverY + 0.30f;
        const float bx = spread * (1.7f + 0.6f * flare) + wave;
        const float by = hoverY + 0.54f - 0.10f * p.overdrive_heat;
        mb.addCapsule(spread * 0.6f, hoverY + 0.14f, mx, my, tendrilR, tendrilR * 0.70f, pal.hull, 3);
        mb.addCapsule(mx, my, bx, by, tendrilR * 0.70f, tendrilR * 0.28f, pal.muscle, 3);
    }

    // 3. Radial corona spikes (flare dramatically in Overdrive)
    const int spikeCount = (anim.tessellationLod == 0) ? 4 : 8;
    if (ridge > 0.06f) {
        const float baseR = 0.24f + 0.08f * mass;
        for (int i = 0; i < spikeCount; ++i) {
            const float ang = (static_cast<float>(i) / static_cast<float>(spikeCount)) * 2.0f * kPi +
                              anim.animTimeSec * (0.25f + 0.75f * p.overdrive_heat);
            const float len = 0.08f + 0.24f * ridge;
            mb.addSpike(std::cos(ang) * baseR, hoverY + std::sin(ang) * baseR,
                        ang, len, 0.045f + 0.02f * flare, pal.armour, pal.core);
        }
    }

    // 4. Central multi-ring bio-nucleus
    const float coreR = 0.22f + 0.12f * mass + 0.03f * pulse;
    mb.addDisc(0.0f, hoverY, coreR, coreR, discSegs, pal.muscle, pal.hull);
    mb.addDisc(0.0f, hoverY, coreR * 0.72f, coreR * 0.72f, discSegs, pal.core, pal.muscle);

    // 5. Orbiting articulated carapace shield plates (pull inward in Stressed/Dormant, flare outward in Overdrive)
    const float shieldOrbit = coreR + 0.08f + 0.12f * flare -
                              (p.behaviour == common::Behaviour::Stressed || p.behaviour == common::Behaviour::Dormant ? 0.06f : 0.0f);
    const float shieldThick = 0.035f + 0.050f * armour;
    const float spin = anim.animTimeSec * (p.behaviour == common::Behaviour::Dormant ? 0.0f : (0.35f + 1.4f * p.overdrive_heat));
    const int shieldCount = (anim.tessellationLod == 0) ? 2 : 3;
    for (int i = 0; i < shieldCount; ++i) {
        const float centerAng = spin + (static_cast<float>(i) / static_cast<float>(shieldCount)) * 2.0f * kPi;
        const float span = (p.behaviour == common::Behaviour::Dormant || p.behaviour == common::Behaviour::Stressed)
            ? 1.55f : 1.05f;
        mb.addArcPlate(0.0f, hoverY, shieldOrbit, shieldOrbit,
                       centerAng - span * 0.5f, centerAng + span * 0.5f,
                       shieldThick, 6, pal.armour);
    }

    // 6. Central mono-iris
    drawEye(mb, 0.0f, hoverY, 0.095f, 0.095f, p, pal, discSegs, anim.gazeX);
}

} // namespace

void MorphologyRig::buildMesh(
    const common::MorphologyParams& params,
    const RigAnimInput& anim,
    RigMesh& outMesh) noexcept
{
    outMesh.clear();

    const Palette pal = resolvePalette(params);
    const float pulseFreq = std::clamp(params.core_pulse_hz, 0.1f, 4.0f);
    const float pulse = (params.behaviour == common::Behaviour::Dormant)
        ? 0.0f
        : (0.5f + 0.5f * std::sin(anim.animTimeSec * pulseFreq * 2.0f * kPi));

    // Micro-tremor jitter under acute Stressed or high Overdrive intensity
    float jitterX = 0.0f;
    float jitterY = 0.0f;
    if (params.tremor_amp > 0.02f && params.behaviour != common::Behaviour::Dormant) {
        const float amp = 0.022f * clamp01(params.tremor_amp);
        jitterX = std::sin(anim.animTimeSec * 47.0f) * amp;
        jitterY = std::cos(anim.animTimeSec * 53.0f) * amp;
    }

    MeshBuilder mb(outMesh, anim.facingDir, jitterX, jitterY);

    switch (params.archetype) {
        case common::BodyArchetype::Biped:
            buildBiped(mb, params, anim, pal, pulse);
            break;
        case common::BodyArchetype::SymbiontCore:
            buildSymbiontCore(mb, params, anim, pal, pulse);
            break;
        case common::BodyArchetype::Quadruped:
        default:
            buildQuadruped(mb, params, anim, pal, pulse);
            break;
    }
}

} // namespace prometheus::body
