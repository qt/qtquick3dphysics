# Copyright (C) 2026 The Qt Company Ltd.
# SPDX-License-Identifier: BSD-3-Clause

set(PROJECT_NAME "test_auto_trianglemesh_description")

qt_internal_add_test(${PROJECT_NAME}
    SOURCES
        tst_trianglemesh_description.cpp
    LIBRARIES
        Qt::Gui
        Qt::Quick3D
        Qt::Quick3DUtilsPrivate
        Qt::Quick3DPhysicsPrivate
)

# The test only uses PhysX types defined in its headers, so it does not link it.
target_include_directories(${PROJECT_NAME} SYSTEM
    PRIVATE
    ../../../src/3rdparty/PhysX/include
    ../../../src/3rdparty/PhysX/pxshared/include
)
if (UNIX OR MINGW)
    # Needed for PxPreprocessor.h error
    if("${CMAKE_BUILD_TYPE}" STREQUAL "Debug")
        qt_internal_extend_target(${PROJECT_NAME} DEFINES _DEBUG)
    else()
        qt_internal_extend_target(${PROJECT_NAME} DEFINES NDEBUG)
    endif()
endif()
qt_internal_extend_target(${PROJECT_NAME} DEFINES PX_PHYSX_STATIC_LIB)
