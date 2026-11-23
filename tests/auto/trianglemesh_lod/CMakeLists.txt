# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

set(PROJECT_NAME "test_auto_trianglemesh_lod")

qt_internal_add_test(${PROJECT_NAME}
    GUI
    QMLTEST
    SOURCES
        ../shared/util.h
        tst_trianglemesh_lod.cpp
    LIBRARIES
        Qt::Core
        Qt::Qml
    TESTDATA
        data/lodquad.mesh
        data/lodtwosubsets.mesh
        data/tst_trianglemesh_lod.qml
        data/tst_trianglemesh_lod_subsets.qml
    BUILTIN_TESTDATA
)

if(QT_BUILD_STANDALONE_TESTS)
    qt_import_qml_plugins(${PROJECT_NAME})
endif()
