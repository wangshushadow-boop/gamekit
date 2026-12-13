include("${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake")
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    # 部分中文 MSVC 环境中 Ninja 读不到 /showIncludes。显式跟踪布局头，
    # 避免同一个 DLL 中的目标文件按不同偏移读取 Game 或 Config。
    file(GLOB_RECURSE nautilus_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/nautilus/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/include/nautilus/*.hpp")
    file(GLOB module_headers CONFIGURE_DEPENDS
        "${GAMEKIT_ROOT}/modules/activities/instance/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/activities/quest/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/activities/world_event/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/behavior/dialogue/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/mail/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/social/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/construction/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/destruction/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/energy/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/logistics/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/network_graph/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/motion/vehicle/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/progression/needs/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/progression/profession/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/progression/research/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/runtime/reservation/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/trade/contract/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/trade/market/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/environment/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/population/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/terrain/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/water/include/gamekit/*/*.hpp"
        "${GAMEKIT_ROOT}/modules/battle/action/include/gamekit/action/*.hpp"
        "${GAMEKIT_ROOT}/modules/battle/ability/include/gamekit/ability/*.hpp"
        "${GAMEKIT_ROOT}/modules/battle/status_effect/include/gamekit/status_effect/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/production/include/gamekit/production/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/access_control/include/gamekit/access_control/*.hpp"
        "${GAMEKIT_ROOT}/modules/runtime/significance/include/gamekit/significance/*.hpp"
        "${GAMEKIT_ROOT}/modules/industry/placement/include/gamekit/placement/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/faction/include/gamekit/faction/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/growth/include/gamekit/growth/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/organization/include/gamekit/organization/*.hpp"
        "${GAMEKIT_ROOT}/modules/runtime/spawn/include/gamekit/spawn/*.hpp"
        "${GAMEKIT_ROOT}/modules/world/weather/include/gamekit/weather/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/reputation/include/gamekit/reputation/*.hpp"
        "${GAMEKIT_ROOT}/modules/community/territory/include/gamekit/territory/*.hpp"
        "${GAMEKIT_ROOT}/modules/activities/objective/include/gamekit/objective/*.hpp"
        "${GAMEKIT_ROOT}/modules/items/loot/include/gamekit/loot/*.hpp"
        "${GAMEKIT_ROOT}/modules/behavior/interaction/include/gamekit/interaction/*.hpp"
        "${GAMEKIT_ROOT}/modules/runtime/interest/include/gamekit/interest/*.hpp"
        "${GAMEKIT_ROOT}/modules/behavior/perception_memory/include/gamekit/perception_memory/*.hpp"
        "${GAMEKIT_ROOT}/modules/behavior/ai/include/gamekit/ai/*.h"
        "${GAMEKIT_ROOT}/modules/behavior/ai/include/gamekit/ai/*.hpp"
        "${GAMEKIT_ROOT}/modules/battle/combat/include/gamekit/combat/*.h"
        "${GAMEKIT_ROOT}/modules/battle/combat/include/gamekit/combat/*.hpp"
        "${GAMEKIT_ROOT}/modules/items/inventory/include/gamekit/inventory/*.hpp"
        "${GAMEKIT_ROOT}/modules/items/equipment/include/gamekit/equipment/*.hpp"
        "${GAMEKIT_ROOT}/modules/trade/economy/include/gamekit/economy/*.hpp"
        "${GAMEKIT_ROOT}/modules/trade/economy/include/gamekit/economy/*.h"
        "${GAMEKIT_ROOT}/modules/motion/physics/include/gamekit/physics/*.hpp")
    list(APPEND nautilus_headers ${module_headers})
    set_property(SOURCE ${NAUTILUS_SOURCES} src/nautilus_api.cpp
        tests/local_players_test.cpp tests/combat_geometry_test.cpp tests/combatants_test.cpp tests/dynamic_gear_test.cpp tests/shared_combat_test.cpp tests/system_boundaries_test.cpp tests/inventory_revision_test.cpp tests/lod_test.cpp tests/scheduler_test.cpp tests/spatial_index_test.cpp tests/performance_benchmark.cpp tests/state_controller_test.cpp tests/ability_test.cpp tests/actor_runtime_test.cpp tests/actor_world_test.cpp tests/actor_simulation_test.cpp tests/systems_test.cpp tests/game_test.cpp tests/planet_test.cpp tests/universe_test.cpp tests/instance_test.cpp tests/scene_ownership_test.cpp tests/scene_parallel_test.cpp tests/travel_roundtrip_test.cpp tests/api_test.c tests/combat_feedback_test.cpp tests/action_test.cpp
        APPEND PROPERTY OBJECT_DEPENDS "${nautilus_headers}")
    set_property(SOURCE tests/interest_test.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${nautilus_headers};${CMAKE_CURRENT_SOURCE_DIR}/server/interest.hpp")
endif()
find_package(yaml-cpp 0.7 CONFIG REQUIRED)
if(NOT TARGET gamekit::production_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_PRODUCTION_YAML=ON")
endif()
if(NOT TARGET gamekit::character_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_CHARACTER_YAML=ON")
endif()
if(NOT TARGET gamekit::inventory_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_INVENTORY_YAML=ON")
endif()
if(NOT TARGET gamekit::equipment_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_EQUIPMENT_YAML=ON")
endif()
if(NOT TARGET gamekit::economy_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_ECONOMY_YAML=ON")
endif()
if(NOT TARGET gamekit::combat_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_COMBAT_YAML=ON")
endif()
if(NOT TARGET gamekit::ai_yaml)
    message(FATAL_ERROR "Nautilus 需要 GAMEKIT_AI_YAML=ON")
endif()
add_library(nautilus_core STATIC ${NAUTILUS_SOURCES})
target_include_directories(nautilus_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(nautilus_core PUBLIC cxx_std_20)
set_target_properties(nautilus_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(nautilus_core PUBLIC
    gamekit::loadouts
    gamekit::trade
    gamekit::profession
    gamekit::environment
    gamekit::needs
    gamekit::social
    gamekit::mail
    gamekit::vehicle
    gamekit::reservation
    gamekit::network_graph
    gamekit::construction
    gamekit::destruction
    gamekit::terrain
    gamekit::water
    gamekit::dialogue
    gamekit::quest
    gamekit::instance
    gamekit::world_event
    gamekit::energy
    gamekit::logistics
    gamekit::population
    gamekit::market
    gamekit::contract
    gamekit::research
    gamekit::movement
    gamekit::actor
    gamekit::simulation
    gamekit::simulation_executor
    gamekit::spatial
    gamekit::common
    gamekit::equipment
    gamekit::character_yaml
    gamekit::inventory
    gamekit::combat
    gamekit::ai
    gamekit::economy
    gamekit::action
    gamekit::ability
    gamekit::status_effect
    gamekit::production
    gamekit::access_control
    gamekit::significance
    gamekit::placement
    gamekit::faction
    gamekit::growth
    gamekit::organization
    gamekit::spawn
    gamekit::weather
    gamekit::reputation
    gamekit::territory
    gamekit::objective
    gamekit::loot
    gamekit::interaction
    gamekit::interest
    gamekit::perception_memory
)
target_link_libraries(nautilus_core PRIVATE gamekit::production_yaml gamekit::combat_yaml gamekit::ai_yaml gamekit::inventory_yaml gamekit::equipment_yaml gamekit::economy_yaml)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(nautilus_core PUBLIC yaml-cpp::yaml-cpp)
else()
    target_link_libraries(nautilus_core PUBLIC yaml-cpp)
endif()
add_library(nautilus_api SHARED src/nautilus_api.cpp src/scene/cartesian_prediction.cpp)
if(NOT EMSCRIPTEN)
    add_executable(nautilus_config_check server/admin/check_config.cpp)
    target_link_libraries(nautilus_config_check PRIVATE nautilus_core)
endif()
target_link_libraries(nautilus_api PRIVATE nautilus_core PUBLIC gamekit::common gamekit::spatial)
target_include_directories(nautilus_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# Godot 自身也可能链接 Jolt。ELF 动态库只导出公开 C ABI，避免两套 Jolt/模板实例发生符号抢占。
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(api_exports "${CMAKE_CURRENT_SOURCE_DIR}/nautilus_api.exports")
    target_link_options(nautilus_api PRIVATE "LINKER:--version-script=${api_exports}")
    set_property(TARGET nautilus_api APPEND PROPERTY LINK_DEPENDS "${api_exports}")
endif()
# 服务端分发客户端基线。引擎专属配置独立打包，不参与游戏业务规则解析。
set(DATA_DIR "${CMAKE_CURRENT_BINARY_DIR}/data")
file(GLOB_RECURSE NAUTILUS_DATA_FILES CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/config" "${CMAKE_CURRENT_SOURCE_DIR}/config/*.yaml")
foreach(file IN LISTS NAUTILUS_DATA_FILES)
    configure_file("config/${file}" "${DATA_DIR}/config/${file}" COPYONLY)
endforeach()
if(BUILD_TESTING)
    include(tests/scenario.cmake)
    add_executable(nautilus_definition_catalog_test tests/definition_catalog_test.cpp)
    target_link_libraries(nautilus_definition_catalog_test PRIVATE nautilus_core)
    add_test(NAME nautilus.definition_catalog COMMAND nautilus_definition_catalog_test "${DATA_DIR}")
    add_executable(nautilus_quest_test tests/quest_test.cpp)
    target_link_libraries(nautilus_quest_test PRIVATE nautilus_core)
    add_test(NAME nautilus.quest COMMAND nautilus_quest_test "${DATA_DIR}")
    add_executable(nautilus_config_test tests/config_test.cpp)
    target_link_libraries(nautilus_config_test PRIVATE nautilus_core)
    add_test(NAME nautilus.config COMMAND nautilus_config_test "${DATA_DIR}")
    add_executable(nautilus_interest_test tests/interest_test.cpp)
    target_link_libraries(nautilus_interest_test PRIVATE nautilus_core)
    add_test(NAME nautilus.interest COMMAND nautilus_interest_test "${DATA_DIR}")
    add_executable(nautilus_local_players_test tests/local_players_test.cpp)
    target_link_libraries(nautilus_local_players_test PRIVATE nautilus_core)
    add_test(NAME nautilus.local_players COMMAND nautilus_local_players_test "${DATA_DIR}")
    add_test(NAME nautilus.warehouse_actions COMMAND nautilus_local_players_test "${DATA_DIR}" warehouse)
    add_executable(nautilus_combat_geometry_test tests/combat_geometry_test.cpp)
    target_link_libraries(nautilus_combat_geometry_test PRIVATE nautilus_core)
    add_test(NAME nautilus.combat_geometry COMMAND nautilus_combat_geometry_test "${DATA_DIR}")
    add_executable(nautilus_combatants_test tests/combatants_test.cpp)
    target_link_libraries(nautilus_combatants_test PRIVATE nautilus_core)
    add_test(NAME nautilus.combatants COMMAND nautilus_combatants_test "${DATA_DIR}")
    add_executable(nautilus_dynamic_gear_test tests/dynamic_gear_test.cpp)
    target_link_libraries(nautilus_dynamic_gear_test PRIVATE nautilus_core)
    add_test(NAME nautilus.dynamic_gear COMMAND nautilus_dynamic_gear_test "${SCENARIO}")
    add_executable(nautilus_shared_combat_test tests/shared_combat_test.cpp)
    target_link_libraries(nautilus_shared_combat_test PRIVATE nautilus_core)
    add_test(NAME nautilus.shared_combat COMMAND nautilus_shared_combat_test "${DATA_DIR}")
    add_executable(nautilus_system_boundaries_test tests/system_boundaries_test.cpp)
    target_link_libraries(nautilus_system_boundaries_test PRIVATE nautilus_core)
    add_test(NAME nautilus.system_boundaries COMMAND nautilus_system_boundaries_test "${DATA_DIR}")
    add_executable(nautilus_inventory_revision_test tests/inventory_revision_test.cpp)
    target_link_libraries(nautilus_inventory_revision_test PRIVATE nautilus_core)
    add_test(NAME nautilus.inventory_revision COMMAND nautilus_inventory_revision_test "${DATA_DIR}")
    add_executable(nautilus_lod_test tests/lod_test.cpp)
    target_link_libraries(nautilus_lod_test PRIVATE nautilus_core)
    add_test(NAME nautilus.lod COMMAND nautilus_lod_test "${DATA_DIR}")
    add_executable(nautilus_scheduler_test tests/scheduler_test.cpp)
    target_link_libraries(nautilus_scheduler_test PRIVATE nautilus_core)
    add_test(NAME nautilus.scheduler COMMAND nautilus_scheduler_test "${DATA_DIR}")
    add_executable(nautilus_spatial_index_test tests/spatial_index_test.cpp)
    target_link_libraries(nautilus_spatial_index_test PRIVATE nautilus_core)
    add_test(NAME nautilus.spatial_index COMMAND nautilus_spatial_index_test)
    add_executable(nautilus_performance_benchmark tests/performance_benchmark.cpp)
    target_link_libraries(nautilus_performance_benchmark PRIVATE nautilus_core)
    add_executable(nautilus_state_controller_test tests/state_controller_test.cpp)
    target_link_libraries(nautilus_state_controller_test PRIVATE nautilus_core)
    add_test(NAME nautilus.state_controller COMMAND nautilus_state_controller_test "${SCENARIO}")
    add_executable(nautilus_ability_test tests/ability_test.cpp)
    target_link_libraries(nautilus_ability_test PRIVATE nautilus_core)
    add_test(NAME nautilus.abilities COMMAND nautilus_ability_test "${SCENARIO}")
    # ECS 基础契约直接链接生产核心。场景用例显式传入各自的测试数据。
    function(nautilus_ecs_test name)
        add_executable(nautilus_${name}_test tests/ecs/${name}_test.cpp)
        target_link_libraries(nautilus_${name}_test PRIVATE nautilus_core)
        if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
            set_property(SOURCE tests/ecs/${name}_test.cpp APPEND PROPERTY OBJECT_DEPENDS "${nautilus_headers}")
        endif()
        add_test(NAME nautilus.ecs.${name} COMMAND nautilus_${name}_test ${ARGN})
    endfunction()
    nautilus_ecs_test(entity_registry)
    nautilus_ecs_test(actor_changes)
    nautilus_ecs_test(system_access)
    nautilus_ecs_test(restore "${SCENARIO}")

    # 业务规则与跨域验收统一使用正式配置和生产核心。
    function(nautilus_business_test path)
        get_filename_component(name "${path}" NAME)
        set(source "tests/business/${path}_test.cpp")
        add_executable(nautilus_business_${name} "${source}")
        target_link_libraries(nautilus_business_${name} PRIVATE nautilus_core)
        if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
            set_property(SOURCE "${source}" APPEND PROPERTY OBJECT_DEPENDS "${nautilus_headers}")
        endif()
        add_test(NAME nautilus.business.${name} COMMAND nautilus_business_${name} "${DATA_DIR}")
    endfunction()
    # B01
    nautilus_business_test(simulation/world_directory)
    # B02
    nautilus_business_test(simulation/scene_travel)
    nautilus_business_test(simulation/characters)
    nautilus_business_test(industry/environment)
    # B03
    nautilus_business_test(simulation/motion)
    nautilus_business_test(simulation/items)
    nautilus_business_test(community/social)
    nautilus_business_test(party_travel)
    # B04
    nautilus_business_test(simulation/combat)
    nautilus_business_test(expedition/vehicles)
    nautilus_business_test(community/diplomacy)
    nautilus_business_test(fleet)
    # B05
    nautilus_business_test(expedition/exploration)
    nautilus_business_test(civilization/payments)
    nautilus_business_test(community/property)
    nautilus_business_test(purchase)
    # B06
    nautilus_business_test(expedition/quests)
    nautilus_business_test(expedition/space_travel)
    nautilus_business_test(industry/terraforming)
    nautilus_business_test(voyage)
    # B07
    nautilus_business_test(industry/construction)
    nautilus_business_test(expedition/dungeons)
    nautilus_business_test(community/law_enforcement)
    nautilus_business_test(outpost)
    # B08
    nautilus_business_test(civilization/population)
    nautilus_business_test(industry/supply_networks)
    nautilus_business_test(expedition/world_events)
    nautilus_business_test(settlement)
    # B09
    nautilus_business_test(civilization/npc)
    nautilus_business_test(civilization/commerce)
    nautilus_business_test(civilization/research)
    nautilus_business_test(deployment)
    nautilus_business_test(exchange)
    # B10
    nautilus_business_test(industry/production)
    nautilus_business_test(community/warfare)
    nautilus_business_test(civilization/city_services)
    nautilus_business_test(industry)
    nautilus_business_test(control)
    # B11
    nautilus_business_test(industry/planetary_engineering)
    nautilus_business_test(civilization/offline)
    nautilus_business_test(engineering)
    nautilus_business_test(handoff)
    # 场景从正式配置启动独立世界，使用宿主命令驱动跨域流程。
    function(nautilus_scenario name)
        set(source "tests/scenarios/${name}_test.cpp")
        add_executable(nautilus_scenario_${name} "${source}")
        target_link_libraries(nautilus_scenario_${name} PRIVATE nautilus_core)
        if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
            set_property(SOURCE "${source}" APPEND PROPERTY OBJECT_DEPENDS "${nautilus_headers}")
        endif()
        add_test(NAME nautilus.scenario.${name} COMMAND nautilus_scenario_${name} "${DATA_DIR}")
        set_tests_properties(nautilus.scenario.${name} PROPERTIES LABELS "G1")
    endfunction()
    # G1.1
    nautilus_scenario(multiplayer_travel)
    nautilus_scenario(voyage_exploration)
    nautilus_scenario(city_challenge)
    # G1.2
    nautilus_scenario(planet_construction)
    nautilus_scenario(player_economy)
    nautilus_scenario(civilization)
    # G1.3
    nautilus_scenario(planetary_warfare)
    nautilus_scenario(planetary_engineering)
    # G1.4
    nautilus_scenario(campaign)

    add_executable(nautilus_actor_world_test tests/actor_world_test.cpp)
    target_link_libraries(nautilus_actor_world_test PRIVATE nautilus_core)
    add_test(NAME nautilus.actor_world COMMAND nautilus_actor_world_test)
    add_executable(nautilus_actor_runtime_test tests/actor_runtime_test.cpp)
    target_link_libraries(nautilus_actor_runtime_test PRIVATE nautilus_core)
    add_test(NAME nautilus.actor_runtime COMMAND nautilus_actor_runtime_test)
    add_executable(nautilus_motion_policy_test tests/motion_policy_test.cpp)
    target_link_libraries(nautilus_motion_policy_test PRIVATE nautilus_core)
    add_test(NAME nautilus.motion_policy COMMAND nautilus_motion_policy_test)
    add_executable(nautilus_actor_simulation_test tests/actor_simulation_test.cpp)
    target_link_libraries(nautilus_actor_simulation_test PRIVATE nautilus_core)
    add_test(NAME nautilus.actor_simulation COMMAND nautilus_actor_simulation_test "${DATA_DIR}")
    add_executable(nautilus_systems_test tests/systems_test.cpp)
    target_link_libraries(nautilus_systems_test PRIVATE nautilus_core)
    add_test(NAME nautilus.systems COMMAND nautilus_systems_test "${DATA_DIR}")
    add_executable(nautilus_test tests/game_test.cpp)
    target_link_libraries(nautilus_test PRIVATE nautilus_core)
    add_test(NAME nautilus.core COMMAND nautilus_test "${SCENARIO}")
    add_executable(nautilus_combat_feedback_test tests/combat_feedback_test.cpp)
    target_link_libraries(nautilus_combat_feedback_test PRIVATE nautilus_core)
    add_test(NAME nautilus.combat_feedback COMMAND nautilus_combat_feedback_test "${FEEDBACK_SCENARIO}" "${NEUTRAL_SCENARIO}")
    add_executable(nautilus_action_test tests/action_test.cpp)
    target_link_libraries(nautilus_action_test PRIVATE nautilus_core)
    add_test(NAME nautilus.actions COMMAND nautilus_action_test "${SCENARIO}")
    add_executable(nautilus_planet_test tests/planet_test.cpp)
    target_link_libraries(nautilus_planet_test PRIVATE nautilus_core)
    add_test(NAME nautilus.planet COMMAND nautilus_planet_test "${DATA_DIR}")
    add_executable(nautilus_universe_test tests/universe_test.cpp)
    target_link_libraries(nautilus_universe_test PRIVATE nautilus_core)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_universe_test PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(nautilus_universe_test PRIVATE yaml-cpp)
    endif()
    add_test(NAME nautilus.universe COMMAND nautilus_universe_test "${SCENARIO}")
    add_executable(nautilus_scene_parallel_test tests/scene_parallel_test.cpp)
    target_link_libraries(nautilus_scene_parallel_test PRIVATE nautilus_core)
    add_test(NAME nautilus.scene_parallel COMMAND nautilus_scene_parallel_test "${SCENARIO}")
    set_tests_properties(nautilus.scene_parallel PROPERTIES TIMEOUT 90)
    add_executable(nautilus_instance_test tests/instance_test.cpp)
    target_link_libraries(nautilus_instance_test PRIVATE nautilus_core)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_instance_test PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(nautilus_instance_test PRIVATE yaml-cpp)
    endif()
    add_test(NAME nautilus.instances COMMAND nautilus_instance_test "${SCENARIO}")
    add_executable(nautilus_scene_ownership_test tests/scene_ownership_test.cpp)
    target_link_libraries(nautilus_scene_ownership_test PRIVATE nautilus_core)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_scene_ownership_test PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(nautilus_scene_ownership_test PRIVATE yaml-cpp)
    endif()
    add_test(NAME nautilus.scene_ownership COMMAND nautilus_scene_ownership_test "${SCENARIO}")
    add_executable(nautilus_home_facility_test tests/home_facility_test.cpp)
    target_link_libraries(nautilus_home_facility_test PRIVATE nautilus_api)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_home_facility_test PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(nautilus_home_facility_test PRIVATE yaml-cpp)
    endif()
    add_test(NAME nautilus.home_facilities COMMAND nautilus_home_facility_test "${DATA_DIR}")
    add_executable(nautilus_cartesian_prediction_test tests/cartesian_prediction_test.cpp src/scene/cartesian_prediction.cpp)
    target_link_libraries(nautilus_cartesian_prediction_test PRIVATE nautilus_core)
    add_test(NAME nautilus.cartesian_prediction COMMAND nautilus_cartesian_prediction_test "${SCENARIO}")
    add_executable(nautilus_api_test tests/api_test.c)
    target_link_libraries(nautilus_api_test PRIVATE nautilus_api)
    add_test(NAME nautilus.c_api COMMAND nautilus_api_test "${SCENARIO}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET gamekit::physics_backend)
    option(NAUTILUS_BUILD_SERVER "Build the Nautilus WebRTC server" ON)
    set(build_nautilus_server ${NAUTILUS_BUILD_SERVER})
endif()
if(GAMEKIT_BUILD_GODOT OR build_nautilus_server)
    add_subdirectory(network)
endif()
if(TARGET gamekit::physics_backend)
    target_sources(nautilus_core PRIVATE server/planet_physics.cpp)
    target_link_libraries(nautilus_core PRIVATE gamekit::physics_backend)
    target_compile_definitions(nautilus_core PRIVATE NAUTILUS_PLANET_PHYSICS)
    target_sources(nautilus_api PRIVATE src/surface/motion_prediction.cpp)
    target_link_libraries(nautilus_api PRIVATE gamekit::physics_backend)
    if(BUILD_TESTING)
        add_executable(nautilus_planet_motion_test tests/planet_motion_test.cpp)
        target_link_libraries(nautilus_planet_motion_test PRIVATE nautilus_core gamekit::physics_backend)
        add_test(NAME nautilus.planet_motion COMMAND nautilus_planet_motion_test)
        # 直接编译正式 C ABI 实现，避免同一测试进程链接两份 Jolt Runtime。
        add_executable(nautilus_motion_prediction_test tests/motion_prediction_test.cpp src/surface/motion_prediction.cpp)
        target_link_libraries(nautilus_motion_prediction_test PRIVATE nautilus_core gamekit::physics_backend)
        add_test(NAME nautilus.motion_collision COMMAND nautilus_motion_prediction_test "${DATA_DIR}" collision)
        add_test(NAME nautilus.motion_prediction COMMAND nautilus_motion_prediction_test "${DATA_DIR}" "${PREDICTION_SCENARIO}")
    endif()
else()
    target_sources(nautilus_api PRIVATE src/surface/motion_prediction_unavailable.cpp)
endif()

# 持久化仅依赖 Linux 文件锁、SQLite 和线程，双人往返可在没有 WebRTC 的主机上验收。
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND (BUILD_TESTING OR build_nautilus_server))
    if(TARGET gamekit::physics_backend)
        find_package(SQLite3 REQUIRED)
    else()
        find_package(SQLite3 QUIET)
    endif()
    if(SQLite3_FOUND)
        find_package(Threads REQUIRED)
        add_library(nautilus_world_store STATIC server/world_store.cpp server/native_connection.cpp)
        target_link_libraries(nautilus_world_store PUBLIC nautilus_core SQLite::SQLite3 Threads::Threads)
        add_executable(nautilus_world_tool server/admin/world_tool.cpp)
        target_link_libraries(nautilus_world_tool PRIVATE nautilus_world_store)
        if(TARGET yaml-cpp::yaml-cpp)
            target_link_libraries(nautilus_world_store PRIVATE yaml-cpp::yaml-cpp)
        else()
            target_link_libraries(nautilus_world_store PRIVATE yaml-cpp)
        endif()
    endif()
endif()
if(BUILD_TESTING)
    add_executable(nautilus_admin_runtime_test tests/admin_runtime_test.cpp server/admin/runtime.cpp)
    target_link_libraries(nautilus_admin_runtime_test PRIVATE nautilus_core)
    add_test(NAME nautilus.admin_runtime COMMAND nautilus_admin_runtime_test "${DATA_DIR}")
    add_executable(nautilus_travel_roundtrip_test tests/travel_roundtrip_test.cpp)
    target_link_libraries(nautilus_travel_roundtrip_test PRIVATE nautilus_core)
    add_test(NAME nautilus.travel_roundtrip COMMAND nautilus_travel_roundtrip_test "${DATA_DIR}")
    if(TARGET nautilus_world_store)
        target_link_libraries(nautilus_travel_roundtrip_test PRIVATE nautilus_world_store)
        target_compile_definitions(nautilus_travel_roundtrip_test PRIVATE NAUTILUS_TEST_SQLITE)
        add_test(NAME nautilus.travel_sqlite COMMAND nautilus_travel_roundtrip_test "${DATA_DIR}" sqlite)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET gamekit::physics_backend)
        add_executable(nautilus_scene_stress tests/scene_stress.cpp)
        target_link_libraries(nautilus_scene_stress PRIVATE nautilus_core)
        add_test(NAME nautilus.scene_density COMMAND nautilus_scene_stress "${DATA_DIR}" 2 16 150 2 0 1)
        set_tests_properties(nautilus.scene_density PROPERTIES TIMEOUT 90)
        add_executable(nautilus_scene_store_test tests/scene_store_test.cpp)
        target_link_libraries(nautilus_scene_store_test PRIVATE nautilus_world_store)
        add_test(NAME nautilus.scene_store COMMAND nautilus_scene_store_test "${SCENARIO}")
        add_executable(nautilus_planet_physics_test tests/planet_physics_test.cpp)
        target_link_libraries(nautilus_planet_physics_test PRIVATE nautilus_core)
        add_test(NAME nautilus.planet_physics COMMAND nautilus_planet_physics_test "${DATA_DIR}")
    endif()
endif()
if(build_nautilus_server)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    add_library(nautilus_moving_platform OBJECT server/platform_host.cpp server/moving_platform.cpp)
    target_link_libraries(nautilus_moving_platform PRIVATE nautilus_core gamekit::physics_backend)
    find_package(LibDataChannel CONFIG REQUIRED)
    add_library(nautilus_operations STATIC server/operations/catalog.cpp
        server/operations/engineering.cpp
        server/operations/conflict.cpp
        server/operations/invasion.cpp
        server/operations/market.cpp
        server/operations/research.cpp
        server/operations/care.cpp
        server/operations/estate.cpp
        server/operations/site.cpp
        server/operations/industry.cpp
        server/operations/city.cpp
        server/operations/voyage.cpp
        server/operations/dungeon.cpp
        server/operations/boss.cpp
        server/operations/party.cpp)
    target_link_libraries(nautilus_operations PUBLIC nautilus_core)
    add_executable(nautilus_server
        server/rtc_transport.cpp server/main.cpp server/server_host.cpp
        server/player_session.cpp server/instance_connections.cpp server/admin/runtime.cpp
        $<TARGET_OBJECTS:nautilus_moving_platform>)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_server PRIVATE yaml-cpp::yaml-cpp)
        target_link_libraries(nautilus_operations PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(nautilus_server PRIVATE yaml-cpp)
        target_link_libraries(nautilus_operations PRIVATE yaml-cpp)
    endif()
    target_link_libraries(nautilus_server PRIVATE LibDataChannel::LibDataChannel nautilus_wire nautilus_operations gamekit::physics_backend OpenSSL::Crypto nautilus_world_store)
    if(BUILD_TESTING)
        add_executable(nautilus_scene_messages_test tests/scene_messages_test.cpp server/player_session.cpp)
        target_link_libraries(nautilus_scene_messages_test PRIVATE nautilus_operations nautilus_wire OpenSSL::Crypto)
        if(TARGET yaml-cpp::yaml-cpp)
            target_link_libraries(nautilus_scene_messages_test PRIVATE yaml-cpp::yaml-cpp)
        else()
            target_link_libraries(nautilus_scene_messages_test PRIVATE yaml-cpp)
        endif()
        add_test(NAME nautilus.scene_messages COMMAND nautilus_scene_messages_test "${SCENARIO}")
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        add_test(NAME nautilus.jolt_platform COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/jolt_platform_test.py"
            "$<TARGET_FILE:nautilus_server>" "${DATA_DIR}")
        set_tests_properties(nautilus.jolt_platform PROPERTIES TIMEOUT 30)
    endif()
endif()

# 本地预测与权威模拟的共用回归。只标记当前构建实际启用的后端用例。
if(BUILD_TESTING)
    foreach(simulation_test IN ITEMS actor_simulation motion_policy actions shared_combat
            combat_feedback state_controller planet_motion planet_physics motion_collision
            motion_prediction cartesian_prediction scene_messages)
        if(TEST nautilus.${simulation_test})
            set_property(TEST nautilus.${simulation_test} APPEND PROPERTY LABELS simulation)
        endif()
    endforeach()
endif()
