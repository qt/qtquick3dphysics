// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

// Changes the scene twice before a frame, which lists a new body twice, and
// checks that it is built once: it falls, and frames still run once it is
// deleted.

import QtQuick
import QtTest
import QtQuick3D
import QtQuick3D.Physics

Item {
    id: root
    width: 64
    height: 64

    property int bodiesDeleted: 0

    PhysicsWorld {
        id: world
        gravity: Qt.vector3d(0, -981, 0)
        running: true
        typicalLength: 100
        typicalSpeed: 1000
        minimumTimestep: 15
        maximumTimestep: 15
        scene: inner

        property int frameCount: 0
        onFrameDone: world.frameCount++
    }

    Node {
        id: outer

        Node {
            id: inner
        }
    }

    Component {
        id: bodyComponent
        DynamicRigidBody {
            collisionShapes: SphereShape {}
            Component.onDestruction: root.bodiesDeleted++
        }
    }

    TestCase {
        name: "scene changed twice before a frame"

        function test_body_built_once() {
            let body = bodyComponent.createObject(inner, { y: 100 });
            verify(body);

            // An ancestor and back, so the body is in the scene both times.
            world.scene = outer;
            world.scene = inner;

            tryVerify(() => body.y < 50, 3000, "the body falls");

            body.destroy();
            tryVerify(() => root.bodiesDeleted === 1, 3000, "the body is deleted");

            const frameAtDelete = world.frameCount;
            tryVerify(() => world.frameCount > frameAtDelete + 5, 3000,
                      "frames run after the body is deleted");
        }
    }
}
