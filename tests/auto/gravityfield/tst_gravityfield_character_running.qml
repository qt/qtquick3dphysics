// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtQuick
import QtTest
import QtQuick3D
import QtQuick3D.Physics
import QtQuick3D.Helpers
import QtQuick3D.Physics.Helpers
import QtQuick3D.Physics.TestUtils

// A CharacterController running round a Point field's planet, upright on it. In
// a scene of its own, since a field without shapes acts on every body in it.
Item {
    width: 800
    height: 600
    visible: true

    PhysicsWorld {
        id: world
        // No world gravity: only the field pulls.
        gravity: Qt.vector3d(0, 0, 0)
        running: true
        typicalLength: 10
        typicalSpeed: 100
        minimumTimestep: 15
        maximumTimestep: 15
        forceDebugDraw: true
        scene: viewport.scene
        property int frames: 0
        onFrameDone: {
            world.frames++;
            // Set off once it has come to rest on top of the planet.
            if (world.frames === 30) {
                run.restDistance = runner.position.length();
                runner.movement = Qt.vector3d(run.speed, 0, 0);
            }
            // Counted from a little later, so that setting off does not count.
            if (world.frames > 40 && run.frames < 120) {
                run.frames++;
                if (!(runner.collisions & CharacterController.Down))
                    run.airborne++;
                run.maxLift = Math.max(run.maxLift, runner.position.length() - run.restDistance);
            }
        }
    }

    View3D {
        id: viewport
        anchors.fill: parent

        environment: SceneEnvironment {
            clearColor: "#151a3f"
            backgroundMode: SceneEnvironment.Color
        }

        LookAtNode {
            target: planet
            position: Qt.vector3d(0, 0, -900)
            PerspectiveCamera {
                clipFar: 8000
            }
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-35, 155, 0)
            brightness: 1.5
        }

        // 2000 where the character stands.
        GravityField {
            mode: GravityField.Point
            gravity: 2000
            unitDistance: 230
        }

        StaticRigidBody {
            id: planet
            collisionShapes: SphereShape {
                diameter: 400
            }
            Model {
                source: "#Sphere"
                scale: Qt.vector3d(4, 4, 4)
                materials: PrincipledMaterial {
                    baseColor: "#4f5a7a"
                    roughness: 0.9
                }
            }
        }

        // Its up direction follows its gravity, and its movement turns with it.
        // Upright where it was a step earlier, it steps outward from the surface,
        // three times as far as running straight on does, and at this speed that
        // is enough to lift it off.
        CharacterController {
            id: runner
            position: Qt.vector3d(0, 232, 0)
            rotation: gravityOrientation
            midAirControl: false
            collisionShapes: CapsuleShape {
                height: 40
                diameter: 20
            }
            Model {
                source: "#Cylinder"
                scale: Qt.vector3d(0.2, 0.6, 0.2)
                materials: PrincipledMaterial {
                    baseColor: "#e8a24a"
                    roughness: 0.6
                }
            }
        }

        QtObject {
            id: run
            property real speed: 500
            property real restDistance: 0
            property int frames: 0
            property int airborne: 0
            property real maxLift: 0
        }

        // Upright where it is, it stays on the ground and at the height it rested
        // at. Upright where it was, it is off the ground nearly every frame and up
        // to 1.3 above it.
        PhysicsTestCase {
            name: "CharacterController running round a planet keeps to its surface"
            goalReached: run.frames >= 120 && run.airborne < 10 && run.maxLift < 0.5
        }
    }
}
