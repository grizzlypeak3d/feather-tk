# SPDX-License-Identifier: BSD-3-Clause
# Copyright Contributors to the feather-tk project.

# Precompiled headers: the standard library headers nearly every file
# includes, compiled once per target rather than once per file.
#
#     ftk_precompile_headers(<directory>)
#
# Gives every C++ library and program defined in the directory and below it
# the precompiled header, unless it has one already: one call at the end of a
# project's top-level CMakeLists.txt covers its targets, and a project built
# inside another keeps its own. Not nanobind's own library, which
# nanobind_add_module defines in the directory that calls it. C++ only: C and
# Objective-C++ sources compile as before.
#
# Standard headers only. Our own headers change too often, and a larger
# header measured slower: every file loads it, including the many that do
# not use what was added (nlohmann/json, for example).
#
# ftk_PCH turns it off, and the FTK_PCH environment variable sets its
# default. A build without it is the check that each file includes what it
# uses, which a precompiled header would otherwise hide: continuous
# integration keeps one job that way.

set(ftk_PCH_DEFAULT ON)
if(EMSCRIPTEN)
    set(ftk_PCH_DEFAULT OFF)
endif()
if(DEFINED ENV{FTK_PCH})
    set(ftk_PCH_DEFAULT $ENV{FTK_PCH})
endif()
option(ftk_PCH "Precompiled headers" ${ftk_PCH_DEFAULT})

function(ftk_precompile_headers DIRECTORY)
    if(NOT ftk_PCH)
        return()
    endif()
    # In the function, not beside it: a variable set where this file is
    # included is not seen by a project calling it from its own directory.
    set(ftk_PCH_HEADERS
        <algorithm>
        <array>
        <atomic>
        <chrono>
        <cmath>
        <cstdint>
        <cstring>
        <filesystem>
        <functional>
        <list>
        <map>
        <memory>
        <mutex>
        <optional>
        <set>
        <sstream>
        <string>
        <thread>
        <utility>
        <vector>)
    set(headers)
    foreach(header ${ftk_PCH_HEADERS})
        # The header's own closing bracket would end the expression.
        string(REPLACE ">" "$<ANGLE-R>" header "${header}")
        list(APPEND headers "$<$<COMPILE_LANGUAGE:CXX>:${header}>")
    endforeach()
    set(directories ${DIRECTORY})
    while(directories)
        list(POP_FRONT directories directory)
        get_property(subdirectories DIRECTORY ${directory} PROPERTY SUBDIRECTORIES)
        list(APPEND directories ${subdirectories})
        get_property(targets DIRECTORY ${directory} PROPERTY BUILDSYSTEM_TARGETS)
        foreach(target ${targets})
            get_target_property(type ${target} TYPE)
            if(NOT type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY|EXECUTABLE)$")
                continue()
            endif()
            get_target_property(existing ${target} PRECOMPILE_HEADERS)
            get_target_property(reuse ${target} PRECOMPILE_HEADERS_REUSE_FROM)
            if(existing OR reuse)
                continue()
            endif()
            if(target MATCHES "^nanobind")
                continue()
            endif()
            target_precompile_headers(${target} PRIVATE ${headers})
            # Objective-C and Objective-C++ sources are compiled as C or C++
            # in a project that has not enabled those languages, and the
            # compiler refuses a C++ precompiled header for them.
            get_target_property(sourceDir ${target} SOURCE_DIR)
            get_target_property(sources ${target} SOURCES)
            foreach(source ${sources})
                if(source MATCHES "\\.(m|mm)$" AND NOT source MATCHES "\\$<")
                    if(NOT IS_ABSOLUTE "${source}")
                        set(source "${sourceDir}/${source}")
                    endif()
                    set_property(
                        SOURCE ${source}
                        TARGET_DIRECTORY ${target}
                        PROPERTY SKIP_PRECOMPILE_HEADERS ON)
                endif()
            endforeach()
        endforeach()
    endwhile()
endfunction()
