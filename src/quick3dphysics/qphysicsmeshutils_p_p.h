// Copyright (C) 2022 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only
// Qt-Security score:significant reason:default

#ifndef QPHYSICSMESHUTILS_P_P_H
#define QPHYSICSMESHUTILS_P_P_H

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

#include <QtQuick3DPhysics/qtquick3dphysicsglobal.h>
#include <QtGui/QVector3D>
#include <QtQuick3DUtils/private/qssgmesh_p.h>

#include <optional>

namespace physx {
class PxBoxGeometry;
class PxConvexMesh;
class PxConvexMeshGeometry;
class PxTriangleMesh;
class PxTriangleMeshDesc;
}

QT_BEGIN_NAMESPACE

class QQuick3DGeometry;

namespace QtPhysicsMeshUtils {
// The triangles of a mesh that a PhysX triangle mesh is cooked from. The
// description that desc() returns points into vertices and indices, so it is
// valid for as long as this is around and unchanged. Calling desc() needs
// cooking/PxTriangleMeshDesc.h.
struct Q_QUICK3DPHYSICS_EXPORT TriangleMeshDesc
{
    QByteArray vertices;
    int vertexStride = 0;
    int positionOffset = 0;
    // Empty for a mesh without indices
    QByteArray indices;
    bool sixteenBitIndices = false;

    physx::PxTriangleMeshDesc desc() const;
};

// The offset of the positions in each vertex of mesh, if they are three
// 32-bit floats that fit in each vertex. Otherwise empty, with a warning.
Q_QUICK3DPHYSICS_EXPORT std::optional<int> positionOffset(const QSSGMesh::Mesh &mesh);
// The full detail triangles of mesh. Empty, with a warning, if mesh is not a
// valid list of triangles.
Q_QUICK3DPHYSICS_EXPORT std::optional<TriangleMeshDesc> toPhysXTriangleMeshDesc(const QSSGMesh::Mesh &mesh);

// The offset of the positions in each vertex of geometry, if it holds triangles
// whose positions are 32-bit floats that fit in each vertex. Otherwise empty,
// with a warning.
Q_QUICK3DPHYSICS_EXPORT std::optional<int> positionOffset(const QQuick3DGeometry *geometry);
// The triangles of geometry, if it holds triangles whose positions are 32-bit
// floats, and 16-bit or 32-bit indices, if any. Otherwise empty, with a warning.
Q_QUICK3DPHYSICS_EXPORT std::optional<TriangleMeshDesc>
toPhysXTriangleMeshDesc(const QQuick3DGeometry *geometry);
}

class QQuick3DPhysicsMesh
{
public:
    QQuick3DPhysicsMesh(const QString &qmlSource) : m_meshPath(qmlSource) { }
    QQuick3DPhysicsMesh(const QQuick3DGeometry *geometrySource) : m_meshGeometry(geometrySource) { }
    ~QQuick3DPhysicsMesh();

    QList<QVector3D> positions();

    QPair<QVector3D, QVector3D> bounds()
    {
        loadSsgMesh();
        if (m_ssgMesh.isValid()) {
            auto b = m_ssgMesh.subsets().constFirst().bounds;
            return { b.min, b.max };
        }
        return {};
    }

    void ref() { ++refCount; }
    int deref() { return --refCount; }

    physx::PxConvexMesh *convexMesh();
    physx::PxTriangleMesh *triangleMesh();

    enum MeshType { Convex, Triangle };

private:
    void forgetStalePhysXMeshes();
    void loadSsgMesh();
    physx::PxConvexMesh *convexMeshQmlSource();
    physx::PxConvexMesh *convexMeshGeometrySource();
    physx::PxTriangleMesh *triangleMeshQmlSource();
    physx::PxTriangleMesh *triangleMeshGeometrySource();

    QString m_meshPath;
    const QQuick3DGeometry *m_meshGeometry = nullptr;
    QSSGMesh::Mesh m_ssgMesh;

    physx::PxConvexMesh *m_convexMesh = nullptr;
    physx::PxTriangleMesh *m_triangleMesh = nullptr;
    quint32 m_physicsGeneration = 0;
    int refCount = 0;
};

class QQuick3DPhysicsMeshManager
{
public:
    static QQuick3DPhysicsMesh *getMesh(const QUrl &source, QObject *contextObject);
    static QQuick3DPhysicsMesh *getMesh(QQuick3DGeometry *source);
    static void releaseMesh(QQuick3DPhysicsMesh *mesh);

private:
    static QHash<QString, QQuick3DPhysicsMesh *> sourceMeshHash;
    static QHash<QQuick3DGeometry *, QQuick3DPhysicsMesh *> geometryMeshHash;
};

QT_END_NAMESPACE

#endif // QPHYSICSMESHUTILS_P_P_H
