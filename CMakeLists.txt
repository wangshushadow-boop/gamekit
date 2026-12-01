cmake_minimum_required(VERSION 3.20)
project(GameKit VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 根目录是工程装配入口，核心库、示例、游戏之间保持单向依赖。
set(GAMEKIT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
option(GAMEKIT_BUILD_GAMES "Build game projects" ON)
option(GAMEKIT_BUILD_EXAMPLES "Build web example pages" ON)

if(EMSCRIPTEN)
    set(GAMEKIT_WEB_SITE_DIR "${CMAKE_BINARY_DIR}/site" CACHE PATH "Web deployment directory")
    file(MAKE_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
    include(cmake/WebDependencies.cmake)
    add_subdirectory(adapters/threejs)
    if(GAMEKIT_BUILD_EXAMPLES)
        add_subdirectory(examples)
    endif()
    if(GAMEKIT_BUILD_GAMES)
        add_subdirectory(games/nautilus/adapters/threejs)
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
add_subdirectory(modules/inventory)
add_subdirectory(modules/equipment)
add_subdirectory(modules/combat)
add_subdirectory(modules/ai)
add_subdirectory(modules/economy)

if(GAMEKIT_BUILD_GAMES)
    add_subdirectory(games/nautilus)
endif()
