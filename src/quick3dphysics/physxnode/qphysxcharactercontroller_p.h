// Copyright (C) 2023 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only
// Qt-Security score:significant reason:default

#ifndef PHYSXCHARACTERCONTROLLER_H
#define PHYSXCHARACTERCONTROLLER_H

//
//  W A R N I N G
//  -------------
//
// This file is not part of the Qt API.  It exists purely as an
// implementation detail.  This header file may change from version to
// version without notice, or even be removed.
//
// We mean it.
//

#include "qabstractphysxnode_p.h"
#include "qtconfigmacros.h"

#include <QtGui/QVector3D>

#include <optional>

namespace physx {
class PxCapsuleController;
}

QT_BEGIN_NAMESPACE

class QCharacterController;
class ControllerCallback;
class ControllerFilter;

class QPhysXCharacterController : public QAbstractPhysXNode
{
public:
    QPhysXCharacterController(QCharacterController *frontEnd);
    void cleanup(QPhysXWorld *physX) override;
    void init(QPhysicsWorld *world, QPhysXWorld *physX) override;
    void sync(float deltaTime, QHash<QQuick3DNode *, QMatrix4x4> &transformCache) override;
    QPhysicsMaterial *qtMaterial() const override;
    bool debugGeometryCapability() override;
    DebugDrawBodyType getDebugDrawBodyType() override;
    void detachFrontend() override;
    void updateFilters(QPhysXWorld *physX) override;

    // Where PhysX has the controller, in scene space. The frontend only
    // catches up with it in sync().
    std::optional<QVector3D> simulatedPosition() const;

private:
    void applyFilterData();

    physx::PxCapsuleController *controller = nullptr;
    ControllerCallback *reportCallback = nullptr;
    ControllerFilter *filter = nullptr;
};

QT_END_NAMESPACE

#endif
