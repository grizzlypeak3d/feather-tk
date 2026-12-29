set(HEADERS
    App.h)
set(PRIVATE_HEADERS)

set(SOURCE
    App.cpp
    main.cpp)

add_executable(ftk-resource ${HEADERS} ${PRIVATE_HEADERS} ${SOURCE})

target_link_libraries(ftk-resource ZLIB::ZLIB)

set_target_properties(ftk-resource PROPERTIES FOLDER bin)

# The build runs this program. Windows looks for a program's DLLs beside it
# and on the path, and the dependencies' bin directory is on neither, so a
# shared zlib is copied here.
if(WIN32 AND ZLIB_INCLUDE_DIRS)
    list(GET ZLIB_INCLUDE_DIRS 0 ZLIB_INCLUDE_DIR_FIRST)
    file(GLOB ZLIB_DLLS "${ZLIB_INCLUDE_DIR_FIRST}/../bin/zlib*.dll")
    if(ZLIB_DLLS)
        add_custom_command(
            TARGET ftk-resource POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${ZLIB_DLLS} $<TARGET_FILE_DIR:ftk-resource>)
    endif()
endif()

# Installed only when feather-tk is the project being built. This is a build
# tool -- the libraries run it to turn resources into source -- and inside
# another project the target is already there to be run, so installing it
# only puts a second executable in that project's package, where it has to
# be signed and notarized like an application.
if(PROJECT_IS_TOP_LEVEL)
    set(RUNTIME_DESTINATION "bin")
    install(TARGETS ftk-resource
        EXPORT ftk-resourceTargets
        RUNTIME DESTINATION ${RUNTIME_DESTINATION})
    install(
        EXPORT ftk-resourceTargets
        FILE ftk-resourceTargets.cmake
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ftk"
        NAMESPACE ftk::
        COMPONENT dev)
endif()
