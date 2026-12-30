cmake_minimum_required(VERSION 3.20)
project(Blocks3D LANGUAGES C CXX RC)

file(GLOB_RECURSE BLOCKS3D_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/source/*.cpp")

add_executable(Blocks3D WIN32
    ${BLOCKS3D_SOURCES}
    ThumbnailGeneratorInstance.cpp
    Dialogs.rc)

target_include_directories(Blocks3D PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-source/source/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-deps/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-deps/include/SDL2"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ode/build-blocks3d/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ode/include")

target_compile_definitions(Blocks3D PRIVATE
    WIN32 _WINDOWS NO_SDL_MAIN _ATL_STATIC_REGISTRY)
target_compile_features(Blocks3D PRIVATE cxx_std_14)

target_link_directories(Blocks3D PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-build/build-win32/GLG3Dcpp/Release"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-build/build-win32/G3Dcpp/Release"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-build/build-win32/imgui/Release"
    "${CMAKE_CURRENT_SOURCE_DIR}/../G3D6-deps/lib"
    "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/ode/build-blocks3d/Release")

target_link_libraries(Blocks3D PRIVATE
    GLG3D G3D IMGUI SDL2-static jpeg-static libpng18_static libzs ode_singles
    OpenGL32 Glu32
    Advapi32 Cfgmgr32 Comctl32 Comdlg32 Setupapi Shell32 Ole32 OleAut32 Uuid
    User32 Gdi32 Winmm Ws2_32 Winhttp Gdiplus)

set_target_properties(Blocks3D PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_custom_command(TARGET Blocks3D POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/content"
        "$<TARGET_FILE_DIR:Blocks3D>/content")
