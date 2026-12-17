set(HEADERS
    Export.h
    GL.h
    Init.h
    Mesh.h
    OffscreenBuffer.h
    Render.h
    Shader.h
    System.h
    Texture.h
    TextureAtlas.h
    Util.h
    Window.h)
set(PRIVATE_HEADERS
    RenderPrivate.h)

set(SOURCE
    Init.cpp
    Mesh.cpp
    Mesh.cpp
    OffscreenBuffer.cpp
    Render.cpp
    RenderPrims.cpp
    RenderShaders.cpp
    Shader.cpp
    System.cpp
    Texture.cpp
    TextureAtlas.cpp
    Util.cpp
    Window.cpp)

add_library(ftkGL ${HEADERS} ${PRIVATE_HEADERS} ${SOURCE})
# Private when building, so this library's own API is dllexport here and
# dllimport to everything else. Public when static, which a consumer does
# have to know: the API then carries no declspec at all.
if(BUILD_SHARED_LIBS)
    target_compile_definitions(ftkGL PRIVATE FTK_GL_EXPORTS)
else()
    target_compile_definitions(ftkGL PUBLIC FTK_GL_STATIC)
endif()

# The API asked for first; see gl::getAPI() for the one in use.
if(${ftk_API} STREQUAL "GL_4_1_Debug")
    target_compile_definitions(ftkGL PUBLIC FTK_API_GL_4_1)
else()
    target_compile_definitions(ftkGL PUBLIC FTK_API_${ftk_API})
endif()
if(ftk_SDL2)
    target_compile_definitions(ftkGL PUBLIC FTK_SDL2)
elseif(ftk_SDL3)
    target_compile_definitions(ftkGL PUBLIC FTK_SDL3)
endif()

target_include_directories(ftkGL
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/lib>
        $<BUILD_INTERFACE:${ftk_GLAD_DIR}>
        $<INSTALL_INTERFACE:include>)

# glad's source, compiled here rather than into a library of its own: it is a
# table of function pointers filled in at run time, and a second copy is a
# second table that nobody fills.
target_sources(ftkGL PRIVATE ${ftk_GLAD_SOURCE})

# glad's own export macros, the same shape as FTK_UI_API and the rest:
# EXPORT is public so a consumer's headers declare the pointers dllimport,
# and BUILD is private so this library declares them dllexport. Nothing to
# say for a static build, where they are ordinary symbols.
if(BUILD_SHARED_LIBS)
    target_compile_definitions(ftkGL
        PUBLIC GLAD_API_CALL_EXPORT
        PRIVATE GLAD_API_CALL_EXPORT_BUILD)
endif()

target_link_libraries(ftkGL PUBLIC ftkCore)
if(APPLE)
    # For the defaults registered before SDL starts; see System.cpp.
    target_link_libraries(ftkGL PRIVATE "-framework Foundation")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # No OpenGL ES framework: the functions are reached through SDL's
    # loader (gladLoadGLES2 in Init.cpp), never linked, and on iOS the
    # application draws through Metal with this library unused. The
    # framework is deprecated there and its presence in the binary is
    # what App Store review would notice.
elseif(NOT EMSCRIPTEN)
    target_link_libraries(ftkGL PRIVATE OpenGL::GL ${CMAKE_DL_LIBS})
endif()
# Public because this is not the only library that calls SDL: the UI does,
# for the window and the clipboard, and so does tlRender for the audio. A
# private link reaches them anyway while everything is static -- the symbols
# wait for the program, or a static SDL is folded into this library and
# re-exported -- and stops reaching them the moment either becomes shared.
if(EMSCRIPTEN)
    # The port flags on the compile and link lines carry SDL.
elseif(ftk_SDL2)
    target_link_libraries(ftkGL PUBLIC SDL2::SDL2)
elseif(ftk_SDL3)
    target_link_libraries(ftkGL PUBLIC SDL3::SDL3)
endif()

set_target_properties(ftkGL PROPERTIES FOLDER lib)
set_target_properties(ftkGL PROPERTIES PUBLIC_HEADER "${HEADERS}")

install(
    TARGETS ftkGL
    EXPORT ftkGLTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT dev
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION bin
    PUBLIC_HEADER DESTINATION include/ftk/GL COMPONENT dev)
install(
    EXPORT ftkGLTargets
    FILE ftkGLTargets.cmake
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ftk"
    NAMESPACE ftk::
    COMPONENT dev)
