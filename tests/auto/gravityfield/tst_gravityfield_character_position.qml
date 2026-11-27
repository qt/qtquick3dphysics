// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

import QtCore
import QtQuick
import QtTest
import QtQuick3D
import QtQuick3D.Physics
import QtQuick3D.Helpers
import QtQuick3D.Physics.Helpers
import QtQuick3D.Physics.TestUtils

// Where a Point field takes a CharacterController to be. In a scene of its own,
// since a field without shapes acts on every body in it.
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
            // Teleported once, far from the planet, while still falling towards
            // it. At rest it would be grounded, and a grounded character takes
            // only a step of its gravity, not a speed it keeps.
            if (world.frames === 10)
                lifted.teleport(Qt.vector3d(0, 4000, 0));
            if (world.frames > 10)
                lift.frames++;
        }
    }

    View3D {
        id: viewport
        anchors.fill: parent

        environment: SceneEnvironment {
            clearColor: "#151a3f"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        LookAtNode {
            target: lifted
            position: Qt.vector3d(0, 100, -400)
            PerspectiveCamera {
                clipFar: 8000
            }
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-35, 155, 0)
            brightness: 1.5
            ambientColor: "#3a3a44"
            castsShadow: false
            shadowFactor: 100
        }

        // About 600 where the character is teleported from, and a ten-thousandth
        // of 2000 where it is teleported to.
        GravityField {
            mode: GravityField.Point
            gravity: 2000
            unitDistance: 40
        }

        StaticRigidBody {
            collisionShapes: SphereShape {
                diameter: 20
            }
            Model {
                source: "#Sphere"
                scale: Qt.vector3d(0.2, 0.2, 0.2)
                materials: PrincipledMaterial {
                    baseColor: "#4f5a7a"
                    roughness: 0.9
                }
            }
        }

        // The field must pull it as it is where PhysX has it. The frontend's
        // position is still the one from before the teleport, and a frame of the
        // planet's pull taken there would send it off at about 9 per second.
        CharacterController {
            id: lifted
            position: Qt.vector3d(0, 80, 0)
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
            id: lift
            property int frames: 0
        }

        // Under the pull where it is, it falls well under 1 in this time; with a
        // frame of the planet's, about 5.
        PhysicsTestCase {
            name: "GravityField pulls a CharacterController where it is, not where it was"
            goalReached: lift.frames >= 40 && Math.abs(lifted.position.y - 4000) < 1
        }
    }
}
