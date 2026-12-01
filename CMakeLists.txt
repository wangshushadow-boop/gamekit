cmake_minimum_required(VERSION 3.20)
project(GameKit VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)

# 角色、背包、装备、战斗计算、AI 算法模块已实现，其余暂为 INTERFACE 占位目标。
add_subdirectory(common)
add_subdirectory(modules/character)
add_subdirectory(modules/inventory)
add_subdirectory(modules/equipment)
add_subdirectory(modules/combat)
add_subdirectory(modules/ai)
add_subdirectory(modules/economy)

add_subdirectory(examples/nautilus)
