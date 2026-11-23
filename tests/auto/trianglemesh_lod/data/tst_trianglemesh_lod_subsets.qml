// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtTest
import QtQuick3D
import QtQuick3D.Physics
import QtQuick
import QtQuick3D.Physics.TestUtils

// lodtwosubsets.mesh has two subsets, each a 50x50 quad at y = 0, centred at x = -35 and
// x = 35, with one level of detail, a quad at y = 10 above it. As the asset importers
// write them, the indices of each subset's level of detail come before its full detail
// indices, so the level of detail of the second subset lies between the two full detail
// ranges. The indices are 32-bit, where lodquad.mesh has 16-bit ones. Only the full
// detail quads of both subsets should end up in the collision mesh, so a ball dropped
// onto each subset comes to rest on its full detail quad. It would rest on the level of
// detail if that were there, and fall through if the subset were missing.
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
                source: "lodtwosubsets.mesh"
            }
        }

        DynamicRigidBody {
            id: firstBall
            position: Qt.vector3d(-35, 25, 0)
            collisionShapes: SphereShape {
                diameter: 10
            }
        }

        DynamicRigidBody {
            id: secondBall
            position: Qt.vector3d(35, 25, 0)
            collisionShapes: SphereShape {
                diameter: 10
            }
        }
    }

    function restsOnFullDetail(ball) {
        return Math.abs(ball.position.y - 5) < 0.5;
    }

    // A ball that falls through the collision mesh passes y = radius too, so both
    // have to stay there for several samples in a row.
    Timer {
        interval: 100
        repeat: true
        running: samplesAtRest < 5
        onTriggered: {
            const atRest = restsOnFullDetail(firstBall) && restsOnFullDetail(secondBall);
            samplesAtRest = atRest ? samplesAtRest + 1 : 0;
        }
    }

    PhysicsTestCase {
        name: "RestsOnFullDetailOfBothSubsets"
        goalReached: samplesAtRest >= 5
    }
}
