cmake_minimum_required(VERSION 3.20)
project(GameKitWebDemo LANGUAGES CXX)
if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "请使用 emcmake 配置 Web Demo")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 保留 YAML 解析和核心错误处理所需的异常支持。
add_compile_options(-fexceptions)
# WASM 必须编译本地 yaml-cpp 源码，不使用 FetchContent 或网络下载。
set(YAML_CPP_SOURCE_DIR "" CACHE PATH "Local yaml-cpp 0.8.0 source directory")
if(DEFINED ENV{YAML_CPP_SOURCE_DIR} AND NOT "$ENV{YAML_CPP_SOURCE_DIR}" STREQUAL "")
    set(YAML_CPP_SOURCE_DIR "$ENV{YAML_CPP_SOURCE_DIR}")
endif()
if(NOT YAML_CPP_SOURCE_DIR)
    foreach(candidate "${CMAKE_CURRENT_SOURCE_DIR}/../../build/deps/yaml-cpp"
                      "${CMAKE_BINARY_DIR}/_deps/yaml_cpp-src")
        if(EXISTS "${candidate}/CMakeLists.txt")
            set(YAML_CPP_SOURCE_DIR "${candidate}")
            break()
        endif()
    endforeach()
endif()
if(YAML_CPP_SOURCE_DIR)
    get_filename_component(YAML_CPP_SOURCE_DIR "${YAML_CPP_SOURCE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
endif()
if(NOT EXISTS "${YAML_CPP_SOURCE_DIR}/CMakeLists.txt" OR NOT EXISTS "${YAML_CPP_SOURCE_DIR}/include/yaml-cpp/yaml.h")
    message(FATAL_ERROR "缺少本地 yaml-cpp 源码。请在仓库根目录手动执行：\n  mkdir -p build/deps\n  git clone --depth 1 --branch 0.8.0 https://github.com/jbeder/yaml-cpp.git build/deps/yaml-cpp\n  export YAML_CPP_SOURCE_DIR=\"$PWD/build/deps/yaml-cpp\"")
endif()
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory("${YAML_CPP_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/local-yaml-cpp" EXCLUDE_FROM_ALL)
set(CHARACTER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/character")
add_executable(character
    "${CHARACTER_DIR}/src/character_api.cpp"
    "${CHARACTER_DIR}/src/character_manager.cpp"
    "${CHARACTER_DIR}/src/template_loader.cpp"
)
target_include_directories(character PRIVATE "${CHARACTER_DIR}/include")
target_link_libraries(character PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(character PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(character PRIVATE
    --no-entry
    -fexceptions
    "-sMODULARIZE=1"
    "-sEXPORT_NAME=createCharacterModule"
    "-sENVIRONMENT=web,node"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sWASM_BIGINT=1"
    "-sEXPORTED_FUNCTIONS=['_character_create_context','_character_destroy_context','_character_load_template','_character_create','_character_create_batch','_character_destroy','_character_get_count','_character_get_snapshot_stride','_character_get_snapshots','_character_apply_health_delta','_character_apply_stamina_delta','_character_set_modifier','_character_remove_modifiers','_character_set_transform','_malloc','_free']"
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/example.yaml@/templates/example.yaml\""
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/archer.yaml@/templates/archer.yaml\""
)
# 页面与 WASM 一起部署；不提交编译产物。
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/site")
foreach(file index.html main.js character-client.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${CMAKE_BINARY_DIR}/site/${file}" COPYONLY)
endforeach()

# 背包使用同一 SDK、独立 WASM 模块，不依赖角色模块。
set(INVENTORY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/inventory")
add_executable(inventory "${INVENTORY_DIR}/src/inventory_manager.cpp" "${INVENTORY_DIR}/src/template_loader.cpp" "${INVENTORY_DIR}/src/inventory_api.cpp")
target_include_directories(inventory PRIVATE "${INVENTORY_DIR}/include")
target_link_libraries(inventory PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(inventory PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(inventory PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createInventoryModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_inventory_create_context','_inventory_destroy_context','_inventory_load_template','_inventory_create','_inventory_destroy','_inventory_get_info','_inventory_get_item_stride','_inventory_get_items','_inventory_add','_inventory_remove','_inventory_split','_inventory_merge','_inventory_transfer','_malloc','_free']"
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/example.yaml@/templates/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/templates/bread.yaml\""
)
foreach(file inventory.html inventory-client.js inventory-page.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${CMAKE_BINARY_DIR}/site/${file}" COPYONLY)
endforeach()

# 装备集成场景：三模块在同一 WASM 内共享 Context，不复制游戏状态。
set(EQUIPMENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/equipment")
add_executable(equipment
    "${CHARACTER_DIR}/src/character_manager.cpp" "${CHARACTER_DIR}/src/template_loader.cpp" "${CHARACTER_DIR}/src/character_api.cpp"
    "${INVENTORY_DIR}/src/inventory_manager.cpp" "${INVENTORY_DIR}/src/template_loader.cpp" "${INVENTORY_DIR}/src/inventory_api.cpp"
    "${EQUIPMENT_DIR}/src/equipment_manager.cpp" "${EQUIPMENT_DIR}/src/template_loader.cpp" "${EQUIPMENT_DIR}/src/equipment_api.cpp"
)
target_include_directories(equipment PRIVATE "${CHARACTER_DIR}/include" "${INVENTORY_DIR}/include" "${EQUIPMENT_DIR}/include")
target_link_libraries(equipment PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(equipment PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(equipment PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createEquipmentModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_character_create_context','_character_destroy_context','_character_load_template','_character_create','_character_create_batch','_character_destroy','_character_get_count','_character_get_snapshot_stride','_character_get_snapshots','_character_apply_health_delta','_character_apply_stamina_delta','_character_set_modifier','_character_remove_modifiers','_character_set_transform','_inventory_create_context','_inventory_destroy_context','_inventory_load_template','_inventory_create','_inventory_destroy','_inventory_get_info','_inventory_get_item_stride','_inventory_get_items','_inventory_add','_inventory_remove','_inventory_split','_inventory_merge','_inventory_transfer','_equipment_create_context','_equipment_destroy_context','_equipment_load_template','_equipment_attach','_equipment_detach','_equipment_equip','_equipment_unequip','_equipment_swap','_equipment_get_loadout_stride','_equipment_get_loadout','_malloc','_free']"
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/example.yaml@/character/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/example.yaml@/inventory/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/inventory/bread.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/steel_sword.yaml@/inventory/steel_sword.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/iron_helmet.yaml@/inventory/iron_helmet.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/example.yaml@/equipment/example.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/steel_sword.yaml@/equipment/steel_sword.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/iron_helmet.yaml@/equipment/iron_helmet.yaml\""
)
foreach(file equipment.html equipment-client.js equipment-page.js demo.html demo-page.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${CMAKE_BINARY_DIR}/site/${file}" COPYONLY)
endforeach()

# Combat 是独立计算库，组合层只传数值，不跨 WASM 实例传指针。
set(COMBAT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/combat")
add_executable(combat "${COMBAT_DIR}/src/combat_calculator.cpp" "${COMBAT_DIR}/src/template_loader.cpp" "${COMBAT_DIR}/src/combat_api.cpp")
target_include_directories(combat PRIVATE "${COMBAT_DIR}/include")
target_link_libraries(combat PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(combat PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(combat PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createCombatModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_combat_create_context','_combat_destroy_context','_combat_load_template','_combat_get_rule','_combat_calculate_hit','_combat_calculate_damage','_combat_calculate_defense','_combat_calculate_effect','_combat_query_targets','_combat_resolve_attack','_combat_resolve_attacks','_combat_get_attack_input_stride','_combat_get_attack_result_stride','_malloc','_free']"
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/example.yaml@/combat/example.yaml\""
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/armor_ratio.yaml@/combat/armor_ratio.yaml\""
)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/combat-client.js" "${CMAKE_BINARY_DIR}/site/combat-client.js" COPYONLY)

# AI 为独立算法 WASM，Nautilus 直接链接同一 C++ 实现。
set(AI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/ai")
add_executable(ai "${AI_DIR}/src/ai_calculator.cpp" "${AI_DIR}/src/template_loader.cpp" "${AI_DIR}/src/ai_api.cpp")
target_include_directories(ai PRIVATE "${AI_DIR}/include")
target_link_libraries(ai PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(ai PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(ai PRIVATE --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createAiModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_ai_create_context','_ai_destroy_context','_ai_load_template','_ai_get_rule','_ai_calculate_perception','_ai_select_target','_ai_choose_action','_ai_calculate_steering','_ai_calculate_formation','_ai_decide','_ai_decide_batch','_malloc','_free']"
    "SHELL:--embed-file \"${AI_DIR}/templates/example.yaml@/ai/example.yaml\"")
set_property(TARGET ai APPEND PROPERTY LINK_DEPENDS "${AI_DIR}/templates/example.yaml")

# Economy 支持独立钱包与定价；交易复用同一 WASM 的 Inventory。
set(ECONOMY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/economy")
add_executable(economy "${ECONOMY_DIR}/src/economy_manager.cpp" "${ECONOMY_DIR}/src/template_loader.cpp" "${ECONOMY_DIR}/src/economy_api.cpp"
    "${INVENTORY_DIR}/src/inventory_manager.cpp" "${INVENTORY_DIR}/src/template_loader.cpp" "${INVENTORY_DIR}/src/inventory_api.cpp")
target_include_directories(economy PRIVATE "${ECONOMY_DIR}/include" "${INVENTORY_DIR}/include")
target_link_libraries(economy PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(economy PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
target_link_options(economy PRIVATE --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createEconomyModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_economy_create_context','_economy_destroy_context','_economy_register_currency','_economy_load_template','_economy_create_wallet','_economy_destroy_wallet','_economy_get_balance','_economy_deposit','_economy_withdraw','_economy_transfer','_economy_calculate_price','_economy_quote','_economy_buy','_economy_sell','_economy_get_ledger_count','_economy_get_record_stride','_economy_get_ledger','_inventory_create_context','_inventory_destroy_context','_inventory_load_template','_inventory_create','_inventory_get_info','_inventory_get_items','_inventory_add','_malloc','_free']"
    "SHELL:--embed-file \"${ECONOMY_DIR}/templates/example.yaml@/economy/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/economy/bread.yaml\"")
set_property(TARGET economy APPEND PROPERTY LINK_DEPENDS "${ECONOMY_DIR}/templates/example.yaml;${INVENTORY_DIR}/templates/bread.yaml")

# 独立游戏业务 WASM：直接链接 Game Kit C++ 核心，只有游戏级 C API 导出。
set(NAUTILUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/nautilus")
add_executable(nautilus
    "${NAUTILUS_DIR}/src/nautilus_game.cpp" "${NAUTILUS_DIR}/src/sphere.cpp"
    "${NAUTILUS_DIR}/src/config.cpp" "${NAUTILUS_DIR}/src/simulation_clock.cpp"
    "${NAUTILUS_DIR}/src/save.cpp" "${NAUTILUS_DIR}/src/home.cpp" "${NAUTILUS_DIR}/src/planet.cpp" "${NAUTILUS_DIR}/src/ecology.cpp" "${NAUTILUS_DIR}/src/nautilus_api.cpp"
    "${CHARACTER_DIR}/src/character_manager.cpp" "${CHARACTER_DIR}/src/template_loader.cpp"
    "${INVENTORY_DIR}/src/inventory_manager.cpp" "${INVENTORY_DIR}/src/template_loader.cpp"
    "${EQUIPMENT_DIR}/src/equipment_manager.cpp" "${EQUIPMENT_DIR}/src/template_loader.cpp"
    "${COMBAT_DIR}/src/combat_calculator.cpp" "${COMBAT_DIR}/src/template_loader.cpp"
    "${AI_DIR}/src/ai_calculator.cpp" "${AI_DIR}/src/template_loader.cpp"
    "${ECONOMY_DIR}/src/economy_manager.cpp" "${ECONOMY_DIR}/src/template_loader.cpp"
)
target_include_directories(nautilus PRIVATE "${NAUTILUS_DIR}/include" "${CHARACTER_DIR}/include" "${INVENTORY_DIR}/include" "${EQUIPMENT_DIR}/include" "${COMBAT_DIR}/include" "${AI_DIR}/include" "${ECONOMY_DIR}/include")
target_link_libraries(nautilus PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(nautilus PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site/nautilus")
target_link_options(nautilus PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createNautilusModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_nautilus_create','_nautilus_destroy','_nautilus_submit_input','_nautilus_update','_nautilus_pause','_nautilus_get_snapshot','_nautilus_get_bushes','_nautilus_read_events','_nautilus_save','_nautilus_restore','_nautilus_get_shop','_nautilus_save_v2','_nautilus_restore_v2','_nautilus_create_world','_nautilus_get_home','_nautilus_get_buildings','_nautilus_save_v3','_nautilus_restore_v3','_nautilus_create_planet','_nautilus_get_planet','_nautilus_get_terrain','_nautilus_get_resources','_nautilus_save_v4','_nautilus_restore_v4','_malloc','_free']"
    "SHELL:--embed-file \"${NAUTILUS_DIR}/world.yaml@/nautilus/world.yaml\""
    "SHELL:--embed-file \"${NAUTILUS_DIR}/templates@/nautilus/templates\""
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/example.yaml@/nautilus/combat.yaml\""
)
# 模板变更时重新链接嵌入资源。
file(GLOB_RECURSE NAUTILUS_TEMPLATES CONFIGURE_DEPENDS "${NAUTILUS_DIR}/templates/*.yaml")
set_property(TARGET nautilus APPEND PROPERTY LINK_DEPENDS "${NAUTILUS_DIR}/world.yaml;${COMBAT_DIR}/templates/example.yaml;${NAUTILUS_TEMPLATES}")
foreach(file index.html style.css main.js view.js nautilus-client.js planet-view.js planet-menu.js art.js)
    configure_file("${NAUTILUS_DIR}/adapters/threejs/${file}" "${CMAKE_BINARY_DIR}/site/nautilus/${file}" COPYONLY)
endforeach()
