// Copyright (C) 2023 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only
// Qt-Security score:significant reason:default

#include "qcacheutils_p.h"
#include "qmeshshape_p.h"
#include "qphysicsutils_p.h"

#include <QtQuick3D/QQuick3DGeometry>
#include <extensions/PxExtensionsAPI.h>

#include "foundation/PxVec3.h"
#include "cooking/PxConvexMeshDesc.h"
#include "cooking/PxCooking.h"
#include "extensions/PxDefaultStreams.h"

#include <algorithm>

#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>

#include <QtQuick3DUtils/private/qssgmesh_p.h>
#include <QtQuick3DRuntimeRender/private/qssgrenderbuffermanager_p.h>
#include <QtQuick3D/QQuick3DGeometry>

#include "qmeshshape_p.h"
#include "qphysicsworld_p.h"
#include "qphysicsmeshutils_p_p.h"
#include "qstaticphysxobjects_p.h"

QT_BEGIN_NAMESPACE

static bool attributeBySemantic(const QQuick3DGeometry *geometry,
                                QQuick3DGeometry::Attribute::Semantic semantic,
                                QQuick3DGeometry::Attribute *result)
{
    for (int i = 0; i < geometry->attributeCount(); i++) {
        const auto attr = geometry->attribute(i);
        if (attr.semantic == semantic) {
            *result = attr;
            return true;
        }
    }

    return false;
};

static bool isValidPositionLayout(int offset, int stride, qsizetype bufferSize)
{
    const qsizetype positionSize = qsizetype(3 * sizeof(float));
    if (stride <= 0 || offset < 0 || offset + positionSize > stride || bufferSize < stride) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, position attribute (offset"
                   << offset << ") does not fit within stride" << stride << "and buffer size"
                   << bufferSize;
        return false;
    }
    return true;
}

std::optional<int> QtPhysicsMeshUtils::positionOffset(const QQuick3DGeometry *geometry)
{
    if (geometry->primitiveType() != QQuick3DGeometry::PrimitiveType::Triangles) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry primitive type, must be Triangles. ";
        return std::nullopt;
    }

    if (geometry->vertexData().isEmpty()) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, vertexData is empty. ";
        return std::nullopt;
    }

    QQuick3DGeometry::Attribute position;
    if (!attributeBySemantic(geometry, QQuick3DGeometry::Attribute::PositionSemantic, &position)) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, no position attribute found.";
        return std::nullopt;
    }
    if (position.componentType != QQuick3DGeometry::Attribute::F32Type) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, positions must be 32-bit floats.";
        return std::nullopt;
    }

    if (!isValidPositionLayout(position.offset, geometry->stride(), geometry->vertexData().size()))
        return std::nullopt;
    return position.offset;
}

physx::PxTriangleMeshDesc QtPhysicsMeshUtils::TriangleMeshDesc::desc() const
{
    physx::PxTriangleMeshDesc result;
    result.points.count = vertices.size() / vertexStride;
    result.points.stride = vertexStride;
    result.points.data = vertices.constData() + positionOffset;

    if (!indices.isEmpty()) {
        const qsizetype indexSize = sixteenBitIndices ? sizeof(quint16) : sizeof(quint32);
        if (sixteenBitIndices)
            result.flags |= physx::PxMeshFlag::e16_BIT_INDICES;
        result.triangles.data = indices.constData();
        result.triangles.stride = indexSize * 3;
        result.triangles.count = indices.size() / result.triangles.stride;
    }
    return result;
}

std::optional<int> QtPhysicsMeshUtils::positionOffset(const QSSGMesh::Mesh &mesh)
{
    const auto vertexBuffer = mesh.vertexBuffer();
    const auto position = std::find_if(vertexBuffer.entries.cbegin(), vertexBuffer.entries.cend(),
                                       [](const auto &entry) { return entry.name == "attr_pos"; });
    if (position == vertexBuffer.entries.cend()
        || position->componentType != QSSGMesh::Mesh::ComponentType::Float32
        || position->componentCount != 3) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, positions must be three 32-bit floats";
        return std::nullopt;
    }
    if (!isValidPositionLayout(position->offset, vertexBuffer.stride, vertexBuffer.data.size()))
        return std::nullopt;
    return position->offset;
}

// The indices of the full detail triangles of a mesh. A mesh with levels of
// detail keeps the indices of its simplified levels in the same index buffer,
// and only the [offset, offset + count) range of each subset holds the full
// detail ones, so collect those ranges. Empty, with a warning, for an invalid
// mesh.
static QByteArray fullDetailIndices(const QSSGMesh::Mesh &mesh, qsizetype indexSize)
{
    const QByteArray data = mesh.indexBuffer().data;
    const auto subsets = mesh.subsets();

    // Without levels of detail all indices are full detail ones, so the
    // buffer is used as it is.
    const bool hasLods = std::any_of(subsets.cbegin(), subsets.cend(),
                                     [](const auto &subset) { return !subset.lods.isEmpty(); });
    if (!hasLods)
        return data;

    QByteArray result;
    for (const auto &subset : subsets) {
        // Keep whole triangles so that the next subset's triangles stay aligned.
        if (subset.count % 3 != 0) {
            qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, subset" << subset.name
                       << "ends with an incomplete triangle, which is left out";
        }
        const quint64 count = subset.count - subset.count % 3;
        const quint64 begin = quint64(subset.offset) * indexSize;
        const quint64 size = count * indexSize;
        if (begin + size > quint64(data.size())) {
            qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, subset" << subset.name
                       << "is outside the index buffer";
            return {};
        }
        // The subsets of a valid mesh do not overlap, so together they never
        // take more indices than the index buffer holds. Checking that bounds
        // what a malformed mesh can make this allocate.
        if (quint64(result.size()) + size > quint64(data.size())) {
            qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, its subsets take more indices than "
                          "the index buffer holds";
            return {};
        }
        result.append(data.constData() + begin, qsizetype(size));
    }

    if (result.isEmpty())
        qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, its subsets hold no triangles";
    return result;
}

std::optional<QtPhysicsMeshUtils::TriangleMeshDesc>
QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(const QSSGMesh::Mesh &mesh)
{
    // The indices are read as a list of triangles, which would turn strips,
    // fans, lines and points into garbage.
    if (mesh.drawMode() != QSSGMesh::Mesh::DrawMode::Triangles) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, draw mode must be triangles";
        return std::nullopt;
    }

    const auto posOffset = positionOffset(mesh);
    if (!posOffset)
        return std::nullopt;

    TriangleMeshDesc triangles;
    triangles.vertices = mesh.vertexBuffer().data;
    triangles.vertexStride = mesh.vertexBuffer().stride;
    triangles.positionOffset = *posOffset;

    const auto indexBuffer = mesh.indexBuffer();
    if (indexBuffer.data.isEmpty())
        return triangles;

    if (indexBuffer.componentType == QSSGMesh::Mesh::ComponentType::UnsignedInt16) {
        triangles.sixteenBitIndices = true;
    } else if (indexBuffer.componentType != QSSGMesh::Mesh::ComponentType::UnsignedInt32) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid mesh, unsupported index type";
        return std::nullopt;
    }
    triangles.indices = fullDetailIndices(mesh, triangles.sixteenBitIndices ? sizeof(quint16)
                                                                            : sizeof(quint32));
    if (triangles.indices.isEmpty())
        return std::nullopt;
    return triangles;
}

std::optional<QtPhysicsMeshUtils::TriangleMeshDesc>
QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(const QQuick3DGeometry *geometry)
{
    const auto posOffset = positionOffset(geometry);
    if (!posOffset)
        return std::nullopt;

    QtPhysicsMeshUtils::TriangleMeshDesc triangles;
    triangles.vertices = geometry->vertexData();
    triangles.vertexStride = geometry->stride();
    triangles.positionOffset = *posOffset;

    const QByteArray indices = geometry->indexData();
    if (indices.isEmpty())
        return triangles;

    QQuick3DGeometry::Attribute indexAttribute;
    if (!attributeBySemantic(geometry, QQuick3DGeometry::Attribute::IndexSemantic,
                             &indexAttribute)) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, index data present but no "
                      "index attribute found.";
        return std::nullopt;
    }
    if (indexAttribute.componentType == QQuick3DGeometry::Attribute::U16Type) {
        triangles.sixteenBitIndices = true;
    } else if (indexAttribute.componentType != QQuick3DGeometry::Attribute::U32Type) {
        qWarning() << "QQuick3DPhysicsMesh: Invalid geometry, indices must be 16-bit or 32-bit.";
        return std::nullopt;
    }
    triangles.indices = indices;
    return triangles;
}

QQuick3DPhysicsMesh::~QQuick3DPhysicsMesh()
{
    forgetStalePhysXMeshes();
    if (m_convexMesh)
        m_convexMesh->release();
    if (m_triangleMesh)
        m_triangleMesh->release();
}

// Drops the PhysX meshes if they were destroyed together with the PxPhysics that created them.
// That happens when the last PhysicsWorld is destroyed while shapes using this mesh remain, so
// the destructor must not release the meshes again, and the next world must not get them.
void QQuick3DPhysicsMesh::forgetStalePhysXMeshes()
{
    const auto &s_physx = StaticPhysXObjects::getReference();
    if (m_physicsGeneration == s_physx.physicsGeneration)
        return;
    m_convexMesh = nullptr;
    m_triangleMesh = nullptr;
    m_physicsGeneration = s_physx.physicsGeneration;
}

physx::PxConvexMesh *QQuick3DPhysicsMesh::convexMesh()
{
    forgetStalePhysXMeshes();
    if (m_convexMesh != nullptr)
        return m_convexMesh;

    physx::PxPhysics *thePhysics = QPhysicsWorld::getPhysics();
    if (thePhysics == nullptr)
        return nullptr;

    if (m_meshGeometry)
        return convexMeshGeometrySource();
    if (!m_meshPath.isEmpty())
        return convexMeshQmlSource();
    return nullptr;
}

physx::PxTriangleMesh *QQuick3DPhysicsMesh::triangleMesh()
{
    forgetStalePhysXMeshes();
    if (m_triangleMesh != nullptr)
        return m_triangleMesh;

    physx::PxPhysics *thePhysics = QPhysicsWorld::getPhysics();
    if (thePhysics == nullptr)
        return nullptr;

    if (m_meshGeometry)
        return triangleMeshGeometrySource();
    if (!m_meshPath.isEmpty())
        return triangleMeshQmlSource();
    return nullptr;
}

physx::PxConvexMesh *QQuick3DPhysicsMesh::convexMeshQmlSource()
{
    physx::PxPhysics *thePhysics = QPhysicsWorld::getPhysics();

    m_convexMesh = QCacheUtils::readCachedConvexMesh(m_meshPath, *thePhysics);
    if (m_convexMesh != nullptr)
        return m_convexMesh;

    m_convexMesh = QCacheUtils::readCookedConvexMesh(m_meshPath, *thePhysics);
    if (m_convexMesh != nullptr)
        return m_convexMesh;

    loadSsgMesh();

    if (!m_ssgMesh.isValid())
        return nullptr;

    const auto posOffset = QtPhysicsMeshUtils::positionOffset(m_ssgMesh);
    if (!posOffset)
        return nullptr;
    const int vStride = m_ssgMesh.vertexBuffer().stride;
    const int vCount = m_ssgMesh.vertexBuffer().data.size() / vStride;

    qCDebug(lcQuick3dPhysics) << "prepare cooking" << vCount << "verts";

    physx::PxConvexMeshDesc convexDesc;
    convexDesc.points.count = vCount;
    convexDesc.points.stride = vStride;
    convexDesc.points.data = m_ssgMesh.vertexBuffer().data.constData() + *posOffset;
    convexDesc.flags = physx::PxConvexFlag::eCOMPUTE_CONVEX;

    // NOTE: Since we are making a mesh for the convex hull and are only
    // interested in the positions we can Skip the index array.

    physx::PxDefaultMemoryOutputStream buf;
    physx::PxConvexMeshCookingResult::Enum result;
    const auto *cookingParams = QPhysicsWorld::getCookingParams();
    if (cookingParams && ::PxCookConvexMesh(*cookingParams, convexDesc, buf, &result)) {
        auto size = buf.getSize();
        auto *data = buf.getData();
        physx::PxDefaultMemoryInputData input(data, size);
        m_convexMesh = thePhysics->createConvexMesh(input);
        qCDebug(lcQuick3dPhysics) << "Created convex mesh" << m_convexMesh << "for mesh" << this;
        QCacheUtils::writeCachedConvexMesh(m_meshPath, buf);
    } else {
        qCWarning(lcQuick3dPhysics) << "Could not create convex mesh from" << m_meshPath;
    }

    return m_convexMesh;
}

physx::PxConvexMesh *QQuick3DPhysicsMesh::convexMeshGeometrySource()
{
    const auto posOffset = QtPhysicsMeshUtils::positionOffset(m_meshGeometry);
    if (!posOffset)
        return nullptr;
    const QByteArray vertexBuffer = m_meshGeometry->vertexData();
    const auto stride = m_meshGeometry->stride();
    const auto numVertices = vertexBuffer.size() / stride;

    physx::PxConvexMeshDesc convexDesc;
    convexDesc.points.count = numVertices;
    convexDesc.points.stride = stride;
    convexDesc.points.data = vertexBuffer.constData() + *posOffset;
    convexDesc.flags = physx::PxConvexFlag::eCOMPUTE_CONVEX;

    // NOTE: Since we are making a mesh for the convex hull and are only
    // interested in the positions we can Skip the index array.

    const auto *cookingParams = QPhysicsWorld::getCookingParams();
    physx::PxDefaultMemoryOutputStream buf;
    physx::PxConvexMeshCookingResult::Enum result;
    if (cookingParams && ::PxCookConvexMesh(*cookingParams, convexDesc, buf, &result)) {
        auto size = buf.getSize();
        auto *data = buf.getData();
        physx::PxDefaultMemoryInputData input(data, size);
        m_convexMesh = QPhysicsWorld::getPhysics()->createConvexMesh(input);
        qCDebug(lcQuick3dPhysics) << "Created convex mesh" << m_convexMesh << "for mesh" << this;
    } else {
        qCWarning(lcQuick3dPhysics) << "Could not create convex mesh for" << this;
    }

    return m_convexMesh;
}

physx::PxTriangleMesh *QQuick3DPhysicsMesh::triangleMeshQmlSource()
{
    physx::PxPhysics *thePhysics = QPhysicsWorld::getPhysics();

    m_triangleMesh = QCacheUtils::readCachedTriangleMesh(m_meshPath, *thePhysics);
    if (m_triangleMesh != nullptr)
        return m_triangleMesh;

    m_triangleMesh = QCacheUtils::readCookedTriangleMesh(m_meshPath, *thePhysics);
    if (m_triangleMesh != nullptr)
        return m_triangleMesh;

    loadSsgMesh();
    if (!m_ssgMesh.isValid())
        return nullptr;

    const auto triangles = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(m_ssgMesh);
    if (!triangles)
        return nullptr;

    physx::PxDefaultMemoryOutputStream buf;
    physx::PxTriangleMeshCookingResult::Enum result;
    const auto *cookingParams = QPhysicsWorld::getCookingParams();
    if (cookingParams && ::PxCookTriangleMesh(*cookingParams, triangles->desc(), buf, &result)) {
        auto size = buf.getSize();
        auto *data = buf.getData();
        physx::PxDefaultMemoryInputData input(data, size);
        m_triangleMesh = thePhysics->createTriangleMesh(input);
        qCDebug(lcQuick3dPhysics) << "Created triangle mesh" << m_triangleMesh << "for mesh"
                                  << this;
        QCacheUtils::writeCachedTriangleMesh(m_meshPath, buf);
    } else {
        qCWarning(lcQuick3dPhysics) << "Could not create triangle mesh from" << m_meshPath;
    }

    return m_triangleMesh;
}

physx::PxTriangleMesh *QQuick3DPhysicsMesh::triangleMeshGeometrySource()
{
    const auto triangles = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(m_meshGeometry);
    if (!triangles)
        return nullptr;

    physx::PxDefaultMemoryOutputStream buf;
    physx::PxTriangleMeshCookingResult::Enum result;
    const auto *cookingParams = QPhysicsWorld::getCookingParams();
    if (cookingParams && ::PxCookTriangleMesh(*cookingParams, triangles->desc(), buf, &result)) {
        auto size = buf.getSize();
        auto *data = buf.getData();
        physx::PxDefaultMemoryInputData input(data, size);
        m_triangleMesh = QPhysicsWorld::getPhysics()->createTriangleMesh(input);
        qCDebug(lcQuick3dPhysics) << "Created triangle mesh" << m_triangleMesh << "for mesh"
                                  << this;
    } else {
        qCWarning(lcQuick3dPhysics) << "Could not create triangle mesh for" << this;
    }

    return m_triangleMesh;
}

void QQuick3DPhysicsMesh::loadSsgMesh()
{
    if (m_ssgMesh.isValid())
        return;

    // A bit ugly to use QSSGRenderPath here but it is just a wrapper for
    // a QString and its hash.
    // Security note: m_meshPath is a user provided file but QSSGBufferManager::loadMeshData is
    // assumed to handle invalid meshes
    m_ssgMesh = QSSGBufferManager::loadMeshData(QSSGRenderPath(m_meshPath));

    static const char *compTypes[] = { "Null",  "UnsignedInt8",  "Int8",    "UnsignedInt16",
                                       "Int16", "UnsignedInt32", "Int32",   "UnsignedInt64",
                                       "Int64", "Float16",       "Float32", "Float64" };

    qCDebug(lcQuick3dPhysics) << "Loaded SSG mesh from" << m_meshPath << m_ssgMesh.isValid()
                              << "draw" << int(m_ssgMesh.drawMode()) << "wind"
                              << int(m_ssgMesh.winding()) << "subs" << m_ssgMesh.subsets().count()
                              << "attrs" << m_ssgMesh.vertexBuffer().entries.count()
                              << m_ssgMesh.vertexBuffer().data.size() << "stride"
                              << m_ssgMesh.vertexBuffer().stride << "verts"
                              << m_ssgMesh.vertexBuffer().data.size()
                    / m_ssgMesh.vertexBuffer().stride;

    for (auto &v : m_ssgMesh.vertexBuffer().entries) {
        qCDebug(lcQuick3dPhysics) << "  attr" << v.name << compTypes[int(v.componentType)] << "cc"
                                  << v.componentCount << "offs" << v.offset;
    }

    if (m_ssgMesh.isValid()) {
        auto sub = m_ssgMesh.subsets().constFirst();
        qCDebug(lcQuick3dPhysics) << "..." << sub.name << "count" << sub.count << "bounds"
                                  << sub.bounds.min << sub.bounds.max << "offset" << sub.offset;
    }

    if (!m_ssgMesh.isValid())
        qCWarning(lcQuick3dPhysics) << "Could not read mesh from" << m_meshPath;
}

QQuick3DPhysicsMesh *QQuick3DPhysicsMeshManager::getMesh(const QUrl &source, QObject *contextObject)
{
    const QString qmlSource = QQuick3DModel::translateMeshSource(source, contextObject);
    auto *mesh = sourceMeshHash.value(qmlSource);
    if (!mesh) {
        mesh = new QQuick3DPhysicsMesh(qmlSource);
        sourceMeshHash[qmlSource] = mesh;
    }
    mesh->ref();
    return mesh;
}

QQuick3DPhysicsMesh *QQuick3DPhysicsMeshManager::getMesh(QQuick3DGeometry *source)
{
    auto *mesh = geometryMeshHash.value(source);
    if (!mesh) {
        mesh = new QQuick3DPhysicsMesh(source);
        geometryMeshHash.insert(source, mesh);
    }
    mesh->ref();
    return mesh;
}

void QQuick3DPhysicsMeshManager::releaseMesh(QQuick3DPhysicsMesh *mesh)
{
    if (mesh == nullptr || mesh->deref() > 0)
        return;

    qCDebug(lcQuick3dPhysics()) << "deleting mesh" << mesh;
    erase_if(sourceMeshHash, [mesh](std::pair<const QString &, QQuick3DPhysicsMesh *&> h) {
        return h.second == mesh;
    });
    erase_if(geometryMeshHash, [mesh](std::pair<QQuick3DGeometry *, QQuick3DPhysicsMesh *&> h) {
        return h.second == mesh;
    });
    delete mesh;
}

QHash<QString, QQuick3DPhysicsMesh *> QQuick3DPhysicsMeshManager::sourceMeshHash;
QHash<QQuick3DGeometry *, QQuick3DPhysicsMesh *> QQuick3DPhysicsMeshManager::geometryMeshHash;

/////////////////////////////////////////////////////////////////////////////

QMeshShape::~QMeshShape()
{
    delete m_convexGeometry;
    delete m_triangleGeometry;
    if (m_mesh)
        QQuick3DPhysicsMeshManager::releaseMesh(m_mesh);
}

physx::PxGeometry *QMeshShape::getPhysXGeometry()
{
    // The geometry points at a PhysX mesh that dies with the PxPhysics that created it, so a new
    // world needs a new geometry even when nothing else is dirty.
    const auto &s_physx = StaticPhysXObjects::getReference();
    if (m_dirtyPhysx || m_scaleDirty || m_physicsGeneration != s_physx.physicsGeneration)
        updatePhysXGeometry();
    if (shapeType() == MeshType::CONVEX)
        return m_convexGeometry;
    if (shapeType() == MeshType::TRIANGLE)
        return m_triangleGeometry;

    Q_UNREACHABLE_RETURN(nullptr);
}

void QMeshShape::updatePhysXGeometry()
{
    delete m_convexGeometry;
    delete m_triangleGeometry;
    m_convexGeometry = nullptr;
    m_triangleGeometry = nullptr;
    m_physicsGeneration = StaticPhysXObjects::getReference().physicsGeneration;

    if (!m_mesh)
        return;

    auto *convexMesh = shapeType() == MeshType::CONVEX ? m_mesh->convexMesh() : nullptr;
    auto *triangleMesh = shapeType() == MeshType::TRIANGLE ? m_mesh->triangleMesh() : nullptr;
    if (!convexMesh && !triangleMesh)
        return;

    auto meshScale = sceneScale();
    physx::PxMeshScale scale(physx::PxVec3(meshScale.x(), meshScale.y(), meshScale.z()),
                             physx::PxQuat(physx::PxIdentity));

    if (!QPhysicsUtils::isFinite(meshScale)
        || !(convexMesh ? scale.isValidForConvexMesh() : scale.isValidForTriangleMesh())) {
        qWarning() << "MeshShape: scaled mesh scale" << meshScale << "is invalid, ignoring.";
        m_dirtyPhysx = false;
        return;
    }

    if (convexMesh)
        m_convexGeometry = new physx::PxConvexMeshGeometry(convexMesh, scale);
    if (triangleMesh)
        m_triangleGeometry = new physx::PxTriangleMeshGeometry(triangleMesh, scale);

    m_dirtyPhysx = false;
}

const QUrl &QMeshShape::source() const
{
    return m_meshSource;
}

void QMeshShape::setSource(const QUrl &newSource)
{
    if (m_meshSource == newSource)
        return;
    m_meshSource = newSource;

    // If we get a new source and our mesh was from the old source
    // (meaning it was NOT from a geometry) we deref
    if (m_geometry == nullptr) {
        QQuick3DPhysicsMeshManager::releaseMesh(m_mesh);
        m_mesh = nullptr;
    }

    // Load new mesh only if we don't have a geometry as source
    if (m_geometry == nullptr && !newSource.isEmpty())
        m_mesh = QQuick3DPhysicsMeshManager::getMesh(m_meshSource, this);

    updatePhysXGeometry();
    m_dirtyPhysx = true;

    emit needsRebuild(this);
    emit sourceChanged();
}

QQuick3DGeometry *QMeshShape::geometry() const
{
    return m_geometry;
}

void QMeshShape::setGeometry(QQuick3DGeometry *newGeometry)
{
    if (m_geometry == newGeometry)
        return;
    if (m_geometry)
        m_geometry->disconnect(this);

    m_geometry = newGeometry;

    if (m_geometry != nullptr) {
        connect(m_geometry, &QObject::destroyed, this, &QMeshShape::geometryDestroyed);
        connect(m_geometry, &QQuick3DGeometry::geometryChanged, this,
                &QMeshShape::geometryContentChanged);
    }

    // New geometry means we get a new mesh so deref the old one
    QQuick3DPhysicsMeshManager::releaseMesh(m_mesh);
    m_mesh = nullptr;
    if (m_geometry != nullptr)
        m_mesh = QQuick3DPhysicsMeshManager::getMesh(m_geometry);
    else if (!m_meshSource.isEmpty())
        m_mesh = QQuick3DPhysicsMeshManager::getMesh(m_meshSource, this);

    updatePhysXGeometry();
    m_dirtyPhysx = true;
    emit needsRebuild(this);
    emit geometryChanged();
}

void QMeshShape::geometryDestroyed(QObject *geometry)
{
    Q_ASSERT(m_geometry == geometry);
    // Set geometry to null and the old one will be disconnected and dereferenced
    setGeometry(nullptr);
}

void QMeshShape::geometryContentChanged()
{
    Q_ASSERT(m_geometry != nullptr);
    QQuick3DPhysicsMeshManager::releaseMesh(m_mesh);
    m_mesh = QQuick3DPhysicsMeshManager::getMesh(m_geometry);

    updatePhysXGeometry();
    m_dirtyPhysx = true;
    emit needsRebuild(this);
}

QT_END_NAMESPACE
