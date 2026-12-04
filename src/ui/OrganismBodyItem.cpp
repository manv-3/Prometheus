#include "prometheus/ui/OrganismBodyItem.hpp"
#include "prometheus/ui/OrganismViewModel.hpp"

#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGNode>
#include <QSGVertexColorMaterial>
#include <algorithm>
#include <cmath>

namespace prometheus::ui {

namespace {

unsigned char toPremulByte(float channel, float alpha) noexcept {
    const float v = std::clamp(channel, 0.0f, 1.0f) * std::clamp(alpha, 0.0f, 1.0f);
    return static_cast<unsigned char>(std::clamp(std::round(v * 255.0f), 0.0f, 255.0f));
}

unsigned char toAlphaByte(float alpha) noexcept {
    return static_cast<unsigned char>(std::clamp(std::round(std::clamp(alpha, 0.0f, 1.0f) * 255.0f), 0.0f, 255.0f));
}

struct ParticleColor {
    float r, g, b;
};

ParticleColor particleColorForKind(uint8_t kind, bool dormant) noexcept {
    if (dormant) return {0.50f, 0.52f, 0.56f};
    switch (kind) {
        case 1:  return {0.25f, 0.96f, 0.62f}; // Forage / Recover
        case 2:  return {1.00f, 0.25f, 0.30f}; // Overdrive plasma
        case 3:  return {1.00f, 0.45f, 0.12f}; // Stressed sparks
        default: return {0.32f, 0.82f, 1.00f}; // Ambient / Exploring
    }
}

class DualRigRootNode final : public QSGNode {
public:
    QSGGeometryNode* particleNode{nullptr};
    QSGGeometryNode* bodyNode{nullptr};
};

} // namespace

OrganismBodyItem::OrganismBodyItem(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

void OrganismBodyItem::setViewModel(QObject* vmObj) {
    if (viewModelObj_ == vmObj) return;
    if (viewModelObj_) {
        disconnect(viewModelObj_, nullptr, this, nullptr);
    }
    viewModelObj_ = vmObj;
    vm_ = qobject_cast<OrganismViewModel*>(vmObj);
    if (vm_) {
        connect(vm_, &OrganismViewModel::snapshotChanged, this, &QQuickItem::update);
        connect(vm_, &OrganismViewModel::archetypeChanged, this, &QQuickItem::update);
    }
    emit viewModelChanged();
    update();
}

void OrganismBodyItem::setAnimTimeSec(float t) {
    if (std::abs(anim_.animTimeSec - t) <= 1e-4f) return;
    anim_.animTimeSec = t;
    emit animParamsChanged();
    update();
}

void OrganismBodyItem::setWalkPhase(float p) {
    if (std::abs(anim_.walkPhase - p) <= 1e-4f) return;
    anim_.walkPhase = p;
    emit animParamsChanged();
    update();
}

void OrganismBodyItem::setWalkIntensity(float v) {
    if (std::abs(anim_.walkIntensity - v) <= 1e-4f) return;
    anim_.walkIntensity = v;
    emit animParamsChanged();
    update();
}

void OrganismBodyItem::setFacingDir(int dir) {
    const int norm = (dir < 0) ? -1 : 1;
    if (anim_.facingDir == norm) return;
    anim_.facingDir = norm;
    emit animParamsChanged();
    update();
}

void OrganismBodyItem::setGazeX(float g) {
    const float clamped = std::clamp(g, -1.0f, 1.0f);
    if (std::abs(anim_.gazeX - clamped) <= 1e-4f) return;
    anim_.gazeX = clamped;
    emit animParamsChanged();
    update();
}

QSGNode* OrganismBodyItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    auto* root = static_cast<DualRigRootNode*>(oldNode);
    if (!root) {
        root = new DualRigRootNode();

        // Child 0: Batched particle quads
        auto* pGeom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0, 0, QSGGeometry::UnsignedShortType);
        pGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        auto* pMat = new QSGVertexColorMaterial();
        root->particleNode = new QSGGeometryNode();
        root->particleNode->setGeometry(pGeom);
        root->particleNode->setFlag(QSGNode::OwnsGeometry);
        root->particleNode->setMaterial(pMat);
        root->particleNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(root->particleNode);

        // Child 1: Procedural anatomical body triangles
        auto* bGeom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0, 0, QSGGeometry::UnsignedShortType);
        bGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        auto* bMat = new QSGVertexColorMaterial();
        root->bodyNode = new QSGGeometryNode();
        root->bodyNode->setGeometry(bGeom);
        root->bodyNode->setFlag(QSGNode::OwnsGeometry);
        root->bodyNode->setMaterial(bMat);
        root->bodyNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(root->bodyNode);
    }

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    if (w <= 1.0f || h <= 1.0f || !vm_) {
        root->particleNode->geometry()->allocate(0, 0);
        root->bodyNode->geometry()->allocate(0, 0);
        return root;
    }

    const auto snap = vm_->snapshotPtr();
    if (!snap || snap->budget.render_mode == common::RenderMode::Stealth) {
        root->particleNode->geometry()->allocate(0, 0);
        root->bodyNode->geometry()->allocate(0, 0);
        root->particleNode->markDirty(QSGNode::DirtyGeometry);
        root->bodyNode->markDirty(QSGNode::DirtyGeometry);
        return root;
    }

    const float cx   = w * 0.5f;
    const float cy   = h * 0.5f;
    const float half = std::min(w, h) * 0.44f;

    // 1. Update batched particles (1 quad = 4 vertices, 6 indices per particle)
    const uint32_t pCount = (snap->dormant || snap->budget.render_mode == common::RenderMode::CornerBadge)
        ? 0u
        : std::min<uint32_t>(snap->active_particles, common::ComputeBudget::HARD_MAX_PARTICLES);

    auto* pGeom = root->particleNode->geometry();
    pGeom->allocate(static_cast<int>(pCount * 4u), static_cast<int>(pCount * 6u));
    if (pCount > 0) {
        auto* pv = pGeom->vertexDataAsColoredPoint2D();
        auto* pi = pGeom->indexDataAsUShort();
        for (uint32_t i = 0; i < pCount; ++i) {
            const auto& rp = snap->particles[i];
            const float px = cx + rp.x * (w * 0.48f);
            const float py = cy + rp.y * (h * 0.48f);
            const float rad = std::clamp(1.6f + rp.size * 3.2f, 1.5f, 6.0f);
            const float alpha = std::clamp(rp.life, 0.0f, 1.0f) * 0.85f;
            const ParticleColor pc = particleColorForKind(rp.kind, snap->dormant);

            const unsigned char cr = toPremulByte(pc.r, alpha);
            const unsigned char cg = toPremulByte(pc.g, alpha);
            const unsigned char cb = toPremulByte(pc.b, alpha);
            const unsigned char ca = toAlphaByte(alpha);

            const uint32_t vb = i * 4u;
            // Diamond quad for organic spark silhouette
            pv[vb + 0].set(px,       py - rad, cr, cg, cb, ca);
            pv[vb + 1].set(px + rad, py,       cr, cg, cb, ca);
            pv[vb + 2].set(px,       py + rad, cr, cg, cb, ca);
            pv[vb + 3].set(px - rad, py,       cr, cg, cb, ca);

            const uint32_t ib = i * 6u;
            pi[ib + 0] = static_cast<uint16_t>(vb + 0);
            pi[ib + 1] = static_cast<uint16_t>(vb + 1);
            pi[ib + 2] = static_cast<uint16_t>(vb + 2);
            pi[ib + 3] = static_cast<uint16_t>(vb + 0);
            pi[ib + 4] = static_cast<uint16_t>(vb + 2);
            pi[ib + 5] = static_cast<uint16_t>(vb + 3);
        }
    }
    root->particleNode->markDirty(QSGNode::DirtyGeometry);

    // 2. Build & upload procedural body geometry
    body::RigAnimInput rigIn = anim_;
    rigIn.tessellationLod    = snap->budget.rig_tessellation_lod;
    rigIn.enableVascularGlow = snap->budget.enable_vascular_glow;

    body::MorphologyRig::buildMesh(snap->morph_params, rigIn, scratchMesh_);

    auto* bGeom = root->bodyNode->geometry();
    bGeom->allocate(static_cast<int>(scratchMesh_.vertexCount), static_cast<int>(scratchMesh_.indexCount));
    if (scratchMesh_.vertexCount > 0 && scratchMesh_.indexCount > 0) {
        auto* bv = bGeom->vertexDataAsColoredPoint2D();
        auto* bi = bGeom->indexDataAsUShort();
        for (uint32_t i = 0; i < scratchMesh_.vertexCount; ++i) {
            const auto& v = scratchMesh_.vertices[i];
            bv[i].set(
                cx + v.x * half,
                cy + v.y * half,
                toPremulByte(v.r, v.a),
                toPremulByte(v.g, v.a),
                toPremulByte(v.b, v.a),
                toAlphaByte(v.a));
        }
        for (uint32_t i = 0; i < scratchMesh_.indexCount; ++i) {
            bi[i] = scratchMesh_.indices[i];
        }
    }
    root->bodyNode->markDirty(QSGNode::DirtyGeometry);

    return root;
}

} // namespace prometheus::ui
