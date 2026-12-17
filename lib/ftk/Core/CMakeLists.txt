set(HEADERS
    Assert.h
    Box.h
    BoxInline.h
    BoxPack.h
    CmdLineInline.h
    CmdLine.h
    Color.h
    ColorInline.h
    Command.h
    Context.h
    ContextInline.h
    DiagSystem.h
    Error.h
    Export.h
    FileIO.h
    FileIOInline.h
    FileLogSystem.h
    FontSystem.h
    FontSystemInline.h
    Format.h
    FormatInline.h
    IApp.h
    IBaseSystem.h
    IBaseSystemInline.h
    IRender.h
    ISystem.h
    ImageIO.h
    Image.h
    ImageInline.h
    LogSystem.h
    LRUCache.h
    LRUCacheInline.h
    Math.h
    MathInline.h
    Matrix.h
    MatrixInline.h
    Memory.h
    MemoryInline.h
    Mesh.h
    MeshInline.h
    Noise.h
    OS.h
    Observable.h
    ObservableInline.h
    ObservableList.h
    ObservableListInline.h
    ObservableMap.h
    ObservableMapInline.h
    PNG.h
    Path.h
    PathInline.h
    Random.h
    RandomInline.h
    Range.h
    RangeInline.h
    RenderOptions.h
    RenderOptionsInline.h
    RenderUtil.h
    Size.h
    SizeInline.h
    String.h
    Time.h
    Timer.h
    Util.h
    Vector.h
    VectorInline.h
    Version.h)
set(HEADERS_PRIVATE
    PNGPrivate.h)
set(SOURCE
    Assert.cpp
    Box.cpp
    BoxPack.cpp
    CmdLine.cpp
    Command.cpp
    Color.cpp
    Context.cpp
    DiagSystem.cpp
    Error.cpp
    FileIO.cpp
    FileLogSystem.cpp
    FontSystem.cpp
    Format.cpp
    IApp.cpp
    IBaseSystem.cpp
    IRender.cpp
    ISystem.cpp
    ImageIO.cpp
    Image.cpp
    LogSystem.cpp
    Math.cpp
    Matrix.cpp
    Memory.cpp
    Mesh.cpp
    Noise.cpp
    PNG.cpp
    PNGRead.cpp
    PNGWrite.cpp
    Path.cpp
    OS.cpp
    Random.cpp
    Range.cpp
    RenderOptions.cpp
    RenderUtil.cpp
    Size.cpp
    String.cpp
    Time.cpp
    Timer.cpp
    Vector.cpp)
if(WIN32)
    list(APPEND SOURCE
        ErrorWin32.cpp
        FileIOWin32.cpp
        OSWin32.cpp
        PathWin32.cpp
        TimeWin32.cpp)
else()
    list(APPEND SOURCE
        FileIOUnix.cpp
        OSUnix.cpp
        PathUnix.cpp
        TimeUnix.cpp)
    if(APPLE)
        list(APPEND SOURCE
            PathMacOS.mm)
    endif()
endif()

add_library(ftkCore ${HEADERS} ${HEADERS_PRIVATE} ${SOURCE})

target_compile_definitions(ftkCore PUBLIC $<$<CONFIG:Debug>:FTK_ASSERT>)
# Private when building, so this library's own API is dllexport here and
# dllimport to everything else. Public when static, which a consumer does
# have to know: the API then carries no declspec at all.
if(BUILD_SHARED_LIBS)
    target_compile_definitions(ftkCore PRIVATE FTK_CORE_EXPORTS)
else()
    target_compile_definitions(ftkCore PUBLIC FTK_CORE_STATIC)
endif()

target_include_directories(ftkCore
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/lib>
        $<INSTALL_INTERFACE:include>)

target_link_libraries(ftkCore PUBLIC ftkResource nlohmann_json::nlohmann_json)
if(CMAKE_COMPILER_IS_GNUCXX AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
    target_link_libraries(ftkCore PUBLIC stdc++fs)
endif()
target_link_libraries(ftkCore PRIVATE Freetype::Freetype PNG::PNG)
if(APPLE)
    target_link_libraries(ftkCore PRIVATE "-framework CoreServices" "-framework Foundation")
endif()

set_target_properties(ftkCore PROPERTIES FOLDER lib)
set_target_properties(ftkCore PROPERTIES PUBLIC_HEADER "${HEADERS}")

install(
    TARGETS ftkCore
    EXPORT ftkCoreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT dev
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION bin
    PUBLIC_HEADER DESTINATION include/ftk/Core COMPONENT dev)
install(
    EXPORT ftkCoreTargets
    FILE ftkCoreTargets.cmake
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/ftk"
    NAMESPACE ftk::
    COMPONENT dev)
