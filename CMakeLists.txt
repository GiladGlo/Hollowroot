cmake_minimum_required(VERSION 3.20)
project(Hollowroot CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static MSVC runtime for raylib AND the game (must be set before raylib is added)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# raylib 5.5 is fetched automatically (or point RAYLIB_SOURCE_DIR at a local copy)
# raylib's own F12 screenshot reads the wrong size on scaled (125%) displays: turn it off, the game saves its own
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(SUPPORT_SCREEN_CAPTURE OFF CACHE BOOL "" FORCE)
set(SUPPORT_GIF_RECORDING OFF CACHE BOOL "" FORCE)
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
if(DEFINED RAYLIB_SOURCE_DIR)
    add_subdirectory(${RAYLIB_SOURCE_DIR} raylib)
else()
    FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
endif()

add_executable(Hollowroot src/main.cpp src/Game.cpp src/World.cpp src/Render3D.cpp src/Sprites.cpp src/Foliage.cpp src/SaveGame.cpp src/Audio.cpp)
target_link_libraries(Hollowroot PRIVATE raylib)
if(MSVC)
    target_compile_options(Hollowroot PRIVATE /W4 /permissive-)
    # Release build runs without a console window; selftest still prints via a Debug build
    set_target_properties(Hollowroot PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
else()
    target_compile_options(Hollowroot PRIVATE -Wall -Wextra)
endif()
