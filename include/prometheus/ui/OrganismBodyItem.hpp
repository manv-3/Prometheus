#pragma once

#include "prometheus/body/MorphologyRig.hpp"
#include "prometheus/common/OrganismSnapshot.hpp"
#include <QQuickItem>
#include <memory>

namespace prometheus::ui {

class OrganismViewModel;

/**
 * @brief Qt Scene Graph item rendering PROMETHEUS's procedural anatomy
 *        (MorphologyRig) and batched C++ ParticleSystem particles in two
 *        zero-allocation QSGGeometryNode draw batches.
 */
class OrganismBodyItem : public QQuickItem {
    Q_OBJECT

    Q_PROPERTY(QObject* viewModel     READ viewModel     WRITE setViewModel     NOTIFY viewModelChanged)
    Q_PROPERTY(float    animTimeSec   READ animTimeSec   WRITE setAnimTimeSec   NOTIFY animParamsChanged)
    Q_PROPERTY(float    walkPhase     READ walkPhase     WRITE setWalkPhase     NOTIFY animParamsChanged)
    Q_PROPERTY(float    walkIntensity READ walkIntensity WRITE setWalkIntensity NOTIFY animParamsChanged)
    Q_PROPERTY(int      facingDir     READ facingDir     WRITE setFacingDir     NOTIFY animParamsChanged)
    Q_PROPERTY(float    gazeX         READ gazeX         WRITE setGazeX         NOTIFY animParamsChanged)

public:
    explicit OrganismBodyItem(QQuickItem* parent = nullptr);

    [[nodiscard]] QObject* viewModel() const noexcept { return viewModelObj_; }
    void setViewModel(QObject* vm);

    [[nodiscard]] float animTimeSec() const noexcept { return anim_.animTimeSec; }
    void setAnimTimeSec(float t);

    [[nodiscard]] float walkPhase() const noexcept { return anim_.walkPhase; }
    void setWalkPhase(float p);

    [[nodiscard]] float walkIntensity() const noexcept { return anim_.walkIntensity; }
    void setWalkIntensity(float v);

    [[nodiscard]] int facingDir() const noexcept { return anim_.facingDir; }
    void setFacingDir(int dir);

    [[nodiscard]] float gazeX() const noexcept { return anim_.gazeX; }
    void setGazeX(float g);

signals:
    void viewModelChanged();
    void animParamsChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;

private:
    QObject*          viewModelObj_{nullptr};
    OrganismViewModel* vm_{nullptr};
    body::RigAnimInput anim_{};
    body::RigMesh      scratchMesh_{};
};

} // namespace prometheus::ui
