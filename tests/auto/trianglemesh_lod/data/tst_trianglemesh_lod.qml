// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtTest
import QtQuick3D
import QtQuick3D.Physics
import QtQuick
import QtQuick3D.Physics.TestUtils

// lodquad.mesh holds a 100x100 quad at y = 0 with one level of detail, a quad
// at y = 10, stored in the same index buffer. Only the full detail quad should
// end up in the collision mesh, so a ball dropped from above both comes to rest
// on the full detail quad instead of on the level of detail.
Item {
    width: 640
    height: 480
    visible: true

    property int samplesAtRest: 0

    PhysicsWorld {
        running: true
        scene: viewport.scene
    }

    View3D {
        id: viewport
        anchors.fill: parent

        PerspectiveCamera {
            position: Qt.vector3d(0, 50, 200)
        }

        StaticRigidBody {
            collisionShapes: TriangleMeshShape {
                source: "lodquad.mesh"
            }
        }

        DynamicRigidBody {
            id: ball
            position: Qt.vector3d(0, 25, 0)
            collisionShapes: SphereShape {
                id: sphere
                diameter: 10
            }
        }
    }

    // A ball that falls through the collision mesh passes y = radius too, so it
    // has to stay there for several samples in a row.
    Timer {
        interval: 100
        repeat: true
        running: samplesAtRest < 5
        onTriggered: {
            const onFullDetail = Math.abs(ball.position.y - sphere.diameter / 2) < 0.5;
            samplesAtRest = onFullDetail ? samplesAtRest + 1 : 0;
        }
    }

    PhysicsTestCase {
        name: "RestsOnFullDetail"
        goalReached: samplesAtRest >= 5
    }
}
