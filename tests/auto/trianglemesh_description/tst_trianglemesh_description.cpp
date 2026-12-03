// Copyright (C) 2026 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtTest/QtTest>
#include <QtCore/QBuffer>
#include <QtGui/QVector3D>
#include <QtQuick3D/qquick3dgeometry.h>
#include <QtQuick3DUtils/private/qssgmesh_p.h>
#include <QtQuick3DPhysics/private/qphysicsmeshutils_p_p.h>

#include <cooking/PxTriangleMeshDesc.h>

using namespace Qt::StringLiterals;

using IndexType = QSSGMesh::Mesh::ComponentType;
using GeometryType = QQuick3DGeometry::Attribute::ComponentType;
using DrawMode = QSSGMesh::Mesh::DrawMode;

// The triangle mesh description that both the module and the cooker tool cook,
// from a .mesh file, into a PhysX triangle mesh.
class tst_TriangleMeshDescription : public QObject
{
    Q_OBJECT

private slots:
    void describe_data();
    void describe();
    void rejectsInvalidPositions_data();
    void rejectsInvalidPositions();
    void rejectsUnsupportedIndexTypes_data();
    void rejectsUnsupportedIndexTypes();
    void describeGeometry_data();
    void describeGeometry();
    void rejectsInvalidGeometry_data();
    void rejectsInvalidGeometry();
    void rejectsOtherDrawModes_data();
    void rejectsOtherDrawModes();
    void rejectsTooManySubsetIndices();
    void rejectsSubsetOutsideIndexBuffer();
    void leavesOutIncompleteTriangle();
};

// Builds a mesh with the given positions, indices and subsets. A normal comes
// before the position in each vertex, so that the position is not at the start,
// and integer joint indices come after it, so that attributes that are not 32-bit
// floats are present.
static QSSGMesh::Mesh makeMesh(const QList<QVector3D> &positions, const QList<quint32> &indices,
                               IndexType indexType,
                               const QList<QSSGMesh::AssetMeshSubset> &subsets)
{
    QSSGMesh::AssetVertexEntry normals;
    normals.name = "attr_norm";
    normals.componentCount = 3;
    for (qsizetype i = 0; i < positions.size(); ++i) {
        const QVector3D up(0, 1, 0);
        normals.data.append(reinterpret_cast<const char *>(&up), sizeof(up));
    }

    QSSGMesh::AssetVertexEntry position;
    position.name = "attr_pos";
    position.componentCount = 3;
    position.data = QByteArray(reinterpret_cast<const char *>(positions.constData()),
                               positions.size() * sizeof(QVector3D));

    QSSGMesh::AssetVertexEntry joints;
    joints.name = "attr_joints";
    joints.componentType = IndexType::UnsignedInt32;
    joints.componentCount = 4;
    joints.data = QByteArray(positions.size() * 4 * sizeof(quint32), '\0');

    QByteArray indexData;
    for (const quint32 index : indices) {
        if (indexType == IndexType::UnsignedInt16) {
            const quint16 index16 = index;
            indexData.append(reinterpret_cast<const char *>(&index16), sizeof(index16));
        } else {
            indexData.append(reinterpret_cast<const char *>(&index), sizeof(index));
        }
    }

    return QSSGMesh::Mesh::fromAssetData({ normals, position, joints }, indexData, indexType,
                                         subsets);
}

static QSSGMesh::AssetMeshSubset makeSubset(quint32 offset, quint32 count,
                                            const QList<QSSGMesh::Mesh::Lod> &lods = {})
{
    QSSGMesh::AssetMeshSubset subset;
    subset.name = u"subset"_s;
    subset.offset = offset;
    subset.count = count;
    subset.boundsPositionEntryIndex = 1;
    subset.lods = lods;
    return subset;
}

// A 100x100 quad at y = 0
static QList<QVector3D> quad()
{
    return { { -50, 0, -50 }, { 50, 0, -50 }, { 50, 0, 50 }, { -50, 0, 50 } };
}

static const QList<quint32> quadIndices = { 0, 2, 1, 0, 3, 2 };

// Fills geometry with triangles with the given positions and indices, laid out
// like makeMesh() lays them out. Without an index type the geometry has no
// indices.
static void fillGeometry(QQuick3DGeometry *geometry, const QList<QVector3D> &positions,
                         const QList<quint32> &indices, std::optional<GeometryType> indexType)
{
    const quint32 joints[4] = {};
    QByteArray vertices;
    for (const QVector3D &position : positions) {
        const QVector3D up(0, 1, 0);
        vertices.append(reinterpret_cast<const char *>(&up), sizeof(up));
        vertices.append(reinterpret_cast<const char *>(&position), sizeof(position));
        vertices.append(reinterpret_cast<const char *>(joints), sizeof(joints));
    }
    geometry->setVertexData(vertices);
    geometry->setStride(2 * sizeof(QVector3D) + sizeof(joints));
    geometry->setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
    geometry->addAttribute(QQuick3DGeometry::Attribute::NormalSemantic, 0, GeometryType::F32Type);
    geometry->addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, sizeof(QVector3D),
                           GeometryType::F32Type);
    geometry->addAttribute(QQuick3DGeometry::Attribute::JointSemantic, 2 * sizeof(QVector3D),
                           GeometryType::U32Type);
    if (!indexType)
        return;

    QByteArray indexData;
    for (const quint32 index : indices) {
        if (*indexType == GeometryType::U16Type) {
            const quint16 index16 = index;
            indexData.append(reinterpret_cast<const char *>(&index16), sizeof(index16));
        } else {
            indexData.append(reinterpret_cast<const char *>(&index), sizeof(index));
        }
    }
    geometry->setIndexData(indexData);
    geometry->addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0, *indexType);
}

// The corners of a square, 2 * halfSize wide, centred at x at height y
static QList<QVector3D> square(float x, float y, float halfSize)
{
    return { { x - halfSize, y, -halfSize }, { x + halfSize, y, -halfSize },
             { x + halfSize, y, halfSize }, { x - halfSize, y, halfSize } };
}

// The indices of the two triangles of a square whose corners start at first
static QList<quint32> squareIndices(quint32 first)
{
    return { first, first + 2, first + 1, first, first + 3, first + 2 };
}

static QList<QVector3D> cornersOf(const QList<QVector3D> &positions, const QList<quint32> &indices)
{
    QList<QVector3D> corners;
    for (const quint32 index : indices)
        corners.push_back(positions[index]);
    return corners;
}

// The corners of the described triangles, three per triangle, read the way PhysX
// reads them.
static QList<QVector3D> describedCorners(const physx::PxTriangleMeshDesc &desc)
{
    const bool sixteenBit = desc.flags & physx::PxMeshFlag::e16_BIT_INDICES;
    const auto *triangles = static_cast<const char *>(desc.triangles.data);
    const auto *points = static_cast<const char *>(desc.points.data);

    QList<QVector3D> corners;
    for (physx::PxU32 i = 0; i < desc.triangles.count; ++i) {
        const char *triangle = triangles + i * desc.triangles.stride;
        for (int corner = 0; corner < 3; ++corner) {
            const quint32 index = sixteenBit
                    ? reinterpret_cast<const quint16 *>(triangle)[corner]
                    : reinterpret_cast<const quint32 *>(triangle)[corner];
            if (index >= desc.points.count)
                return {};
            const char *point = points + index * desc.points.stride;
            corners.push_back(*reinterpret_cast<const QVector3D *>(point));
        }
    }
    return corners;
}

void tst_TriangleMeshDescription::describe_data()
{
    QTest::addColumn<QSSGMesh::Mesh>("mesh");
    QTest::addColumn<QList<QVector3D>>("corners");

    const QList<QVector3D> quadPositions = quad();
    const QList<QVector3D> quadCorners = { quadPositions[0], quadPositions[2], quadPositions[1],
                                           quadPositions[0], quadPositions[3], quadPositions[2] };

    QTest::newRow("16-bit indices")
            << makeMesh(quadPositions, quadIndices, IndexType::UnsignedInt16, { makeSubset(0, 6) })
            << quadCorners;
    QTest::newRow("32-bit indices")
            << makeMesh(quadPositions, quadIndices, IndexType::UnsignedInt32, { makeSubset(0, 6) })
            << quadCorners;

    // A level of detail is laid out as the asset importers write it: its indices
    // come before the full detail ones of its subset in the index buffer. Here it is
    // a square at y = 10, above the full detail one, which must be all that is
    // described.
    {
        const QList<QVector3D> positions = square(0, 0, 50) + square(0, 10, 50);
        const QList<quint32> lodIndices = squareIndices(4);
        const QList<quint32> fullIndices = squareIndices(0);
        const auto subset = makeSubset(6, 6, { { 6, 0, 1.0f } });
        const QList<QVector3D> corners = cornersOf(positions, fullIndices);
        QTest::newRow("16-bit indices, level of detail")
                << makeMesh(positions, lodIndices + fullIndices, IndexType::UnsignedInt16,
                            { subset })
                << corners;
        QTest::newRow("32-bit indices, level of detail")
                << makeMesh(positions, lodIndices + fullIndices, IndexType::UnsignedInt32,
                            { subset })
                << corners;
    }

    // Two subsets with a level of detail each, so that the level of detail of the
    // second one lies between the full detail indices of the two.
    {
        const QList<QVector3D> positions = square(-35, 0, 25) + square(-35, 10, 25)
                + square(35, 0, 25) + square(35, 10, 25);
        const QList<quint32> indices = squareIndices(4) + squareIndices(0)
                + squareIndices(12) + squareIndices(8);
        const QList<QVector3D> corners = cornersOf(positions, squareIndices(0) + squareIndices(8));
        QTest::newRow("two subsets, levels of detail")
                << makeMesh(positions, indices, IndexType::UnsignedInt32,
                            { makeSubset(6, 6, { { 6, 0, 1.0f } }),
                              makeSubset(18, 6, { { 6, 12, 1.0f } }) })
                << corners;
    }

    // Only the second subset has a level of detail, which lies between the full
    // detail indices of the two. The first subset is still described.
    {
        const QList<QVector3D> positions = square(-35, 0, 25) + square(35, 0, 25)
                + square(35, 10, 25);
        const QList<quint32> indices = squareIndices(0) + squareIndices(8) + squareIndices(4);
        const QList<QVector3D> corners = cornersOf(positions, squareIndices(0) + squareIndices(4));
        QTest::newRow("two subsets, level of detail on one")
                << makeMesh(positions, indices, IndexType::UnsignedInt32,
                            { makeSubset(0, 6), makeSubset(12, 6, { { 6, 6, 1.0f } }) })
                << corners;
    }
}

void tst_TriangleMeshDescription::describe()
{
    QFETCH(QSSGMesh::Mesh, mesh);
    QFETCH(QList<QVector3D>, corners);
    QVERIFY(mesh.isValid());

    const auto triangles = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh);
    QVERIFY(triangles);
    // What PhysX checks before cooking
    QVERIFY(triangles->desc().isValid());
    QCOMPARE(describedCorners(triangles->desc()), corners);

    // The triangles hold on to the data their description points into, so it stays valid
    // after the mesh it was made from is gone. That mesh is loaded from a saved
    // copy of the mesh of this row, so that it does not share any data with it.
    const auto detached = [&] {
        QBuffer file;
        file.open(QIODevice::ReadWrite);
        mesh.save(&file);
        file.seek(0);
        return QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(QSSGMesh::Mesh::loadMesh(&file));
    }();
    QVERIFY(detached);
    const physx::PxTriangleMeshDesc desc = detached->desc();
    const auto *vertices = detached->vertices.constData();
    QVERIFY(desc.points.data >= vertices
            && desc.points.data < vertices + detached->vertices.size());
    QCOMPARE(desc.triangles.data, static_cast<const void *>(detached->indices.constData()));
    QCOMPARE(describedCorners(desc), corners);
}

void tst_TriangleMeshDescription::rejectsInvalidPositions_data()
{
    QTest::addColumn<QByteArray>("name");
    QTest::addColumn<IndexType>("componentType");
    QTest::addColumn<quint32>("componentCount");

    QTest::newRow("no positions") << QByteArray("attr_uv0") << IndexType::Float32 << 3u;
    QTest::newRow("16-bit floats") << QByteArray("attr_pos") << IndexType::Float16 << 3u;
    QTest::newRow("64-bit floats") << QByteArray("attr_pos") << IndexType::Float64 << 3u;
    QTest::newRow("two components") << QByteArray("attr_pos") << IndexType::Float32 << 2u;
}

// Positions are read as three 32-bit floats, so anything else would be cooked
// as garbage.
void tst_TriangleMeshDescription::rejectsInvalidPositions()
{
    QFETCH(QByteArray, name);
    QFETCH(IndexType, componentType);
    QFETCH(quint32, componentCount);

    QSSGMesh::AssetVertexEntry vertices;
    vertices.name = name;
    vertices.componentType = componentType;
    vertices.componentCount = componentCount;
    vertices.data = QByteArray(4 * componentCount
                                       * QSSGMesh::MeshInternal::byteSizeForComponentType(componentType),
                               '\0');
    const QByteArray indexData(reinterpret_cast<const char *>(quadIndices.constData()),
                               quadIndices.size() * sizeof(quint32));
    // Without positions there is nothing to compute the bounds of the subset from
    auto subset = makeSubset(0, 6);
    subset.boundsPositionEntryIndex = std::numeric_limits<quint32>::max();
    const QSSGMesh::Mesh mesh = QSSGMesh::Mesh::fromAssetData(
            { vertices }, indexData, IndexType::UnsignedInt32, { subset });
    QVERIFY(mesh.isValid());

    // Both the triangle and the convex mesh are cooked from these positions
    QTest::ignoreMessage(QtWarningMsg,
                         "QQuick3DPhysicsMesh: Invalid mesh, positions must be three 32-bit floats");
    QVERIFY(!QtPhysicsMeshUtils::positionOffset(mesh));
    QTest::ignoreMessage(QtWarningMsg,
                         "QQuick3DPhysicsMesh: Invalid mesh, positions must be three 32-bit floats");
    QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh));
}

void tst_TriangleMeshDescription::rejectsUnsupportedIndexTypes_data()
{
    QTest::addColumn<IndexType>("indexType");

    QTest::newRow("8-bit") << IndexType::UnsignedInt8;
    QTest::newRow("signed 32-bit") << IndexType::Int32;
    QTest::newRow("64-bit") << IndexType::UnsignedInt64;
}

// PhysX reads indices as 16-bit or 32-bit unsigned integers only
void tst_TriangleMeshDescription::rejectsUnsupportedIndexTypes()
{
    QFETCH(IndexType, indexType);

    QSSGMesh::AssetVertexEntry position;
    position.name = "attr_pos";
    position.componentCount = 3;
    const QList<QVector3D> positions = quad();
    position.data = QByteArray(reinterpret_cast<const char *>(positions.constData()),
                               positions.size() * sizeof(QVector3D));
    const QByteArray indexData(6 * QSSGMesh::MeshInternal::byteSizeForComponentType(indexType),
                               '\0');
    // The bounds of a subset can only be computed with 16-bit or 32-bit indices
    auto subset = makeSubset(0, 6);
    subset.boundsPositionEntryIndex = std::numeric_limits<quint32>::max();
    const QSSGMesh::Mesh mesh = QSSGMesh::Mesh::fromAssetData({ position }, indexData, indexType,
                                                              { subset });
    QVERIFY(mesh.isValid());

    QTest::ignoreMessage(QtWarningMsg, "QQuick3DPhysicsMesh: Invalid mesh, unsupported index type");
    QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh));
}

void tst_TriangleMeshDescription::describeGeometry_data()
{
    QTest::addColumn<std::optional<GeometryType>>("indexType");

    QTest::newRow("16-bit indices") << std::optional(GeometryType::U16Type);
    QTest::newRow("32-bit indices") << std::optional(GeometryType::U32Type);
    QTest::newRow("no indices") << std::optional<GeometryType>();
}

// A QQuick3DGeometry is described like a mesh, from its own attributes
void tst_TriangleMeshDescription::describeGeometry()
{
    QFETCH(std::optional<GeometryType>, indexType);

    const QList<QVector3D> positions = quad();
    // Without indices, every three vertices are a triangle
    const QList<QVector3D> corners = { positions[0], positions[2], positions[1],
                                       positions[0], positions[3], positions[2] };
    QQuick3DGeometry geometry;
    if (indexType)
        fillGeometry(&geometry, positions, quadIndices, indexType);
    else
        fillGeometry(&geometry, corners, {}, indexType);

    QCOMPARE(QtPhysicsMeshUtils::positionOffset(&geometry), int(sizeof(QVector3D)));
    const auto triangles = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(&geometry);
    QVERIFY(triangles);
    QVERIFY(triangles->desc().isValid());
    QCOMPARE(triangles->sixteenBitIndices, indexType == GeometryType::U16Type);
    if (indexType)
        QCOMPARE(describedCorners(triangles->desc()), corners);
    else
        QVERIFY(triangles->indices.isEmpty());
}

enum class GeometryFault {
    Lines,
    NoVertices,
    NoPositions,
    IntegerPositions,
    PositionsOutsideVertex,
    NoIndexAttribute,
    SignedIndices,
    FloatIndices,
};

void tst_TriangleMeshDescription::rejectsInvalidGeometry_data()
{
    QTest::addColumn<GeometryFault>("fault");
    QTest::addColumn<QString>("message");
    // Whether the fault is in the positions, which convex meshes are cooked from too
    QTest::addColumn<bool>("inPositions");

    QTest::newRow("lines") << GeometryFault::Lines
                           << u"Invalid geometry primitive type, must be Triangles"_s << true;
    QTest::newRow("no vertices") << GeometryFault::NoVertices
                                 << u"Invalid geometry, vertexData is empty"_s << true;
    QTest::newRow("no positions") << GeometryFault::NoPositions
                                  << u"Invalid geometry, no position attribute found"_s << true;
    QTest::newRow("integer positions") << GeometryFault::IntegerPositions
                                       << u"Invalid geometry, positions must be 32-bit floats"_s
                                       << true;
    QTest::newRow("positions outside vertex") << GeometryFault::PositionsOutsideVertex
                                              << u"does not fit within stride"_s << true;
    QTest::newRow("no index attribute")
            << GeometryFault::NoIndexAttribute
            << u"Invalid geometry, index data present but no index attribute found"_s << false;
    QTest::newRow("signed indices") << GeometryFault::SignedIndices
                                    << u"Invalid geometry, indices must be 16-bit or 32-bit"_s
                                    << false;
    QTest::newRow("float indices") << GeometryFault::FloatIndices
                                   << u"Invalid geometry, indices must be 16-bit or 32-bit"_s
                                   << false;
}

// A geometry that is not described is rejected with a warning, instead of
// asserting in a debug build and being cooked as garbage in a release build.
void tst_TriangleMeshDescription::rejectsInvalidGeometry()
{
    QFETCH(GeometryFault, fault);
    QFETCH(QString, message);
    QFETCH(bool, inPositions);

    const QList<QVector3D> positions = quad();
    QQuick3DGeometry geometry;
    std::optional<GeometryType> indexType = GeometryType::U32Type;
    if (fault == GeometryFault::SignedIndices)
        indexType = GeometryType::I32Type;
    else if (fault == GeometryFault::FloatIndices)
        indexType = GeometryType::F32Type;
    fillGeometry(&geometry, positions, quadIndices, indexType);

    switch (fault) {
    case GeometryFault::Lines:
        geometry.setPrimitiveType(QQuick3DGeometry::PrimitiveType::Lines);
        break;
    case GeometryFault::NoVertices:
        geometry.setVertexData({});
        break;
    case GeometryFault::NoPositions:
    case GeometryFault::IntegerPositions:
    case GeometryFault::PositionsOutsideVertex:
    case GeometryFault::NoIndexAttribute: {
        // Built again with only the attributes that the fault leaves
        const QByteArray vertices = geometry.vertexData();
        const QByteArray indexData = geometry.indexData();
        const int stride = geometry.stride();
        geometry.clear();
        geometry.setVertexData(vertices);
        geometry.setStride(stride);
        geometry.setPrimitiveType(QQuick3DGeometry::PrimitiveType::Triangles);
        geometry.setIndexData(indexData);
        int positionOffset = sizeof(QVector3D);
        GeometryType positionType = GeometryType::F32Type;
        if (fault == GeometryFault::IntegerPositions)
            positionType = GeometryType::I32Type;
        else if (fault == GeometryFault::PositionsOutsideVertex)
            positionOffset = stride - sizeof(float);
        if (fault != GeometryFault::NoPositions) {
            geometry.addAttribute(QQuick3DGeometry::Attribute::PositionSemantic, positionOffset,
                                  positionType);
        }
        if (fault != GeometryFault::NoIndexAttribute) {
            geometry.addAttribute(QQuick3DGeometry::Attribute::IndexSemantic, 0,
                                  GeometryType::U32Type);
        }
        break;
    }
    case GeometryFault::SignedIndices:
    case GeometryFault::FloatIndices:
        break;
    }

    const QRegularExpression warning(QRegularExpression::escape(message));
    if (inPositions) {
        QTest::ignoreMessage(QtWarningMsg, warning);
        QVERIFY(!QtPhysicsMeshUtils::positionOffset(&geometry));
    } else {
        QVERIFY(QtPhysicsMeshUtils::positionOffset(&geometry));
    }
    QTest::ignoreMessage(QtWarningMsg, warning);
    QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(&geometry));
}

void tst_TriangleMeshDescription::rejectsOtherDrawModes_data()
{
    QTest::addColumn<DrawMode>("drawMode");
    QTest::addColumn<bool>("accepted");

    QTest::newRow("triangles") << DrawMode::Triangles << true;
    QTest::newRow("triangle strip") << DrawMode::TriangleStrip << false;
    QTest::newRow("triangle fan") << DrawMode::TriangleFan << false;
    QTest::newRow("lines") << DrawMode::Lines << false;
    QTest::newRow("points") << DrawMode::Points << false;
}

// The indices are read as a list of triangles, so a mesh with any other draw
// mode would be cooked as garbage. The importers only write triangles, but the
// file format, and a mesh made from a QQuick3DGeometry, can hold the others.
void tst_TriangleMeshDescription::rejectsOtherDrawModes()
{
    QFETCH(DrawMode, drawMode);
    QFETCH(bool, accepted);

    const QList<QVector3D> positions = square(0, 0, 50);
    const QSSGMesh::Mesh triangles = makeMesh(positions, squareIndices(0),
                                              IndexType::UnsignedInt32, { makeSubset(0, 6) });

    // fromAssetData() takes no draw mode, so runtime data is how this test makes a
    // mesh with another one
    QSSGMesh::RuntimeMeshData data;
    data.m_vertexBuffer = triangles.vertexBuffer().data;
    data.m_stride = triangles.vertexBuffer().stride;
    data.m_indexBuffer = triangles.indexBuffer().data;
    data.m_subsets = triangles.subsets();
    data.m_primitiveType = drawMode;
    for (const auto &entry : triangles.vertexBuffer().entries) {
        if (entry.name != "attr_pos")
            continue;
        auto &position = data.m_attributes[data.m_attributeCount++];
        position.semantic = QSSGMesh::RuntimeMeshData::Attribute::PositionSemantic;
        position.componentType = entry.componentType;
        position.offset = entry.offset;
    }
    auto &index = data.m_attributes[data.m_attributeCount++];
    index.semantic = QSSGMesh::RuntimeMeshData::Attribute::IndexSemantic;
    index.componentType = IndexType::UnsignedInt32;

    QString error;
    const QSSGMesh::Mesh mesh = QSSGMesh::Mesh::fromRuntimeData(data, &error);
    QVERIFY2(mesh.isValid(), qPrintable(error));
    QCOMPARE(mesh.drawMode(), drawMode);

    if (accepted) {
        const auto described = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh);
        QVERIFY(described);
        QCOMPARE(describedCorners(described->desc()), cornersOf(positions, squareIndices(0)));
    } else {
        QTest::ignoreMessage(QtWarningMsg,
                             "QQuick3DPhysicsMesh: Invalid mesh, draw mode must be triangles");
        QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh));
    }
}

// The subsets of a valid mesh do not overlap, so together they never take more
// indices than the index buffer holds. A mesh whose subsets do is rejected,
// rather than having its index buffer copied once per subset.
void tst_TriangleMeshDescription::rejectsTooManySubsetIndices()
{
    const QList<QVector3D> positions = square(0, 0, 50) + square(0, 10, 50);
    const QList<quint32> indices = squareIndices(4) + squareIndices(0);
    const auto wholeBuffer = makeSubset(0, 12, { { 6, 0, 1.0f } });
    const QSSGMesh::Mesh mesh = makeMesh(positions, indices, IndexType::UnsignedInt16,
                                         { wholeBuffer, wholeBuffer });
    QVERIFY(mesh.isValid());

    QTest::ignoreMessage(QtWarningMsg,
                         "QQuick3DPhysicsMesh: Invalid mesh, its subsets take more indices than "
                         "the index buffer holds");
    QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh));
}

void tst_TriangleMeshDescription::rejectsSubsetOutsideIndexBuffer()
{
    const QList<QVector3D> positions = square(0, 0, 50) + square(0, 10, 50);
    const QList<quint32> indices = squareIndices(4) + squareIndices(0);
    const QSSGMesh::Mesh mesh = makeMesh(positions, indices, IndexType::UnsignedInt32,
                                         { makeSubset(9, 6, { { 6, 0, 1.0f } }) });
    QVERIFY(mesh.isValid());

    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"Invalid mesh, subset .* is outside the index buffer"_s));
    QVERIFY(!QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh));
}

// A subset whose count is not a multiple of three ends with an incomplete
// triangle. It is left out, so that the triangles of the next subset stay whole.
void tst_TriangleMeshDescription::leavesOutIncompleteTriangle()
{
    const QList<QVector3D> positions = square(-35, 0, 25) + square(-35, 10, 25)
            + square(35, 0, 25) + square(35, 10, 25);
    const QList<quint32> indices = squareIndices(4) + squareIndices(0) + QList<quint32>{ 0 }
            + squareIndices(12) + squareIndices(8);
    const QSSGMesh::Mesh mesh = makeMesh(positions, indices, IndexType::UnsignedInt32,
                                         { makeSubset(6, 7, { { 6, 0, 1.0f } }),
                                           makeSubset(19, 6, { { 6, 13, 1.0f } }) });
    QVERIFY(mesh.isValid());

    QTest::ignoreMessage(QtWarningMsg,
                         QRegularExpression(u"Invalid mesh, subset .* incomplete triangle"_s));
    const auto triangles = QtPhysicsMeshUtils::toPhysXTriangleMeshDesc(mesh);
    QVERIFY(triangles);
    QVERIFY(triangles->desc().isValid());
    QCOMPARE(describedCorners(triangles->desc()),
             cornersOf(positions, squareIndices(0) + squareIndices(8)));
}

QTEST_APPLESS_MAIN(tst_TriangleMeshDescription)
#include "tst_trianglemesh_description.moc"
