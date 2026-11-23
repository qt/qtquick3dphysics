// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtQuick
import QtQuick3D
import QtQuick3D.Physics

// lodshapes.mesh is a 200x200 square with three levels of detail that have other
// shapes: a diamond, a triangle and a bar. As the asset importers write them, the
// levels of detail are stored in the same index buffer as the full detail square.
// The debug draw shows the collision mesh of the TriangleMeshShape, which must be the
// square alone, without the other shapes drawn on top of it.
Rectangle {
    width: 640
    height: 480
    visible: true

    PhysicsWorld {
        scene: viewport.scene
        forceDebugDraw: true
        running: true
    }

    View3D {
        id: viewport
        anchors.fill: parent
        camera: PerspectiveCamera {
            position: Qt.vector3d(0, 0, 400)
            clipFar: 5000
            clipNear: 1
        }
        DirectionalLight {}

        StaticRigidBody {
            collisionShapes: TriangleMeshShape {
                source: "lodshapes.mesh"
            }
        }
    }
}
