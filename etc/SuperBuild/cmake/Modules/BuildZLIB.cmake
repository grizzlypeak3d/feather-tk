include(ExternalProject)
find_package(Git REQUIRED)

set(ZLIB_GIT_REPOSITORY "https://github.com/madler/zlib.git")
set(ZLIB_GIT_TAG "v1.4")

# One or the other, as the rest of the superbuild is.
set(ZLIB_STATIC ON)
if(BUILD_SHARED_LIBS)
    set(ZLIB_STATIC OFF)
endif()
set(ZLIB_ARGS
    ${ftk_DEPS_ARGS}
    -DZLIB_BUILD_SHARED=${BUILD_SHARED_LIBS}
    -DZLIB_BUILD_STATIC=${ZLIB_STATIC}
    -DZLIB_BUILD_TESTING=OFF)

# With MSVC zlib names its libraries libz (shared) and libzs (static), with
# a "d" in Debug, none of which CMake's FindZLIB looks for: the libraries
# that find zlib with it (libpng, FreeType, and tlRender's) would not find
# this one. The patch keeps the name zlib there (ZLIB-patch/names.patch).
ExternalProject_Add(
    ZLIB
    PREFIX ${CMAKE_CURRENT_BINARY_DIR}/ZLIB
    GIT_REPOSITORY ${ZLIB_GIT_REPOSITORY}
    GIT_TAG ${ZLIB_GIT_TAG}
    PATCH_COMMAND ${CMAKE_COMMAND}
        -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
        -DPATCH_SOURCE_DIR=${CMAKE_CURRENT_BINARY_DIR}/ZLIB/src/ZLIB
        -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/ZLIB-patch/names.patch
        -P ${CMAKE_CURRENT_LIST_DIR}/ApplyPatch.cmake
    LIST_SEPARATOR |
    CMAKE_ARGS ${ZLIB_ARGS})
