cmake_minimum_required(VERSION 3.20)
project(GameKitConsumer LANGUAGES C CXX)
include(CTest)
set(MODULE "" CACHE STRING "单独接入的模块名")
set(available
    ability access_control action actor ai character combat construction contract
    destruction dialogue economy energy environment equipment faction growth
    instance interaction interest inventory logistics loot mail market movement
    navigation needs objective organization perception_memory physics placement
    population production profession quest reputation research reservation
    significance simulation social spatial spawn status_effect terrain territory
    vehicle weather world_event
)
if(NOT MODULE IN_LIST available)
    message(FATAL_ERROR "请选择 -DMODULE，支持 ${available}")
endif()
get_filename_component(kit "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
if(MODULE STREQUAL "movement" OR MODULE STREQUAL "spatial")
    add_subdirectory("${kit}/common" common)
endif()
# 不读取游戏、其他业务模块、引擎 SDK 或根工程的依赖配置。
add_subdirectory("${kit}/modules/${MODULE}" "${MODULE}")
