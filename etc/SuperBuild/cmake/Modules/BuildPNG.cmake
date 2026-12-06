include(ExternalProject)

set(PNG_GIT_REPOSITORY "https://github.com/glennrp/libpng.git")
set(PNG_GIT_TAG "v1.6.59")

set(PNG_DEPS)
if(ftk_ZLIB)
    list(APPEND PNG_DEPS ZLIB)
endif()

set(PNG_SHARED_LIBS ON)
set(PNG_STATIC_LIBS OFF)
if(NOT BUILD_SHARED_LIBS)
    set(PNG_SHARED_LIBS OFF)
    set(PNG_STATIC_LIBS ON)
endif()

set(PNG_ARGS
    ${ftk_DEPS_ARGS}
    -DPNG_SHARED=${PNG_SHARED_LIBS}
    -DPNG_STATIC=${PNG_STATIC_LIBS}
    -DPNG_TESTS=OFF
    # A framework is built on macOS by default, beside the library and
    # nothing uses it.
    -DPNG_FRAMEWORK=OFF
    -DPNG_ARM_NEON=off
    -DSKIP_INSTALL_EXECUTABLES=ON
    -DSKIP_INSTALL_PROGRAMS=ON
    -DSKIP_INSTALL_FILES=ON
    # Built with the install rpath already: libpng installs its shared
    # library twice (its own export and the PNG package), and rewriting the
    # rpath a second time printed install_name_tool errors.
    -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON)

ExternalProject_Add(
    PNG
    PREFIX ${CMAKE_CURRENT_BINARY_DIR}/PNG
    DEPENDS ${PNG_DEPS}
    GIT_REPOSITORY ${PNG_GIT_REPOSITORY}
    GIT_TAG ${PNG_GIT_TAG}
    LIST_SEPARATOR |
    CMAKE_ARGS ${PNG_ARGS})
