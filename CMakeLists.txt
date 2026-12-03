cmake_minimum_required(VERSION 3.20)
project(GameKit VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 根目录是工程装配入口，核心库、示例、游戏之间保持单向依赖。
set(GAMEKIT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
option(GAMEKIT_BUILD_GAMES "Build game projects" ON)
option(GAMEKIT_BUILD_EXAMPLES "Build web example pages" ON)
option(GAMEKIT_BUILD_GODOT "Build the Godot Nautilus client" OFF)
if(MSVC AND GAMEKIT_BUILD_GODOT)
    # 与原生游戏库和 yaml-cpp 使用相同的 CRT，避免 godot-cpp 改写后续配置。
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL" CACHE STRING "MSVC runtime")
    add_compile_options(/utf-8)
endif()

if(EMSCRIPTEN)
    set(GAMEKIT_WEB_SITE_DIR "${CMAKE_BINARY_DIR}/site" CACHE PATH "Web deployment directory")
    file(MAKE_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
    include(cmake/WebDependencies.cmake)
    add_subdirectory(adapters/threejs)
    if(GAMEKIT_BUILD_EXAMPLES)
        add_subdirectory(examples)
    endif()
    return()
endif()

include(CTest)

find_package(yaml-cpp 0.7 CONFIG QUIET)
if(NOT yaml-cpp_FOUND)
    message(FATAL_ERROR "缺少本地 yaml-cpp 0.7+。Ubuntu/Debian 请手动执行：sudo apt install -y libyaml-cpp-dev")
endif()

# 角色、背包、装备、战斗、AI、经济模块均已实现。
add_subdirectory(common)
add_subdirectory(modules/character)
add_subdirectory(modules/action)
add_subdirectory(modules/inventory)
add_subdirectory(modules/equipment)
add_subdirectory(modules/combat)
add_subdirectory(modules/ai)
add_subdirectory(modules/economy)

if(GAMEKIT_BUILD_GAMES)
    add_subdirectory(games/nautilus)
endif()

# Godot 是可选原生客户端，默认构建和 Web 构建不受影响。
if(GAMEKIT_BUILD_GODOT)
    if(NOT GAMEKIT_BUILD_GAMES)
        message(FATAL_ERROR "Godot 客户端需要 GAMEKIT_BUILD_GAMES=ON")
    endif()
    add_subdirectory(adapters/godot/nautilus)
endif()
