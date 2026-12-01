cmake_minimum_required(VERSION 3.20)
project(GameKit VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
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

add_subdirectory(examples/nautilus)
