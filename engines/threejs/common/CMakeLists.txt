# 通用 Game Kit WASM 模块与 JS Client，不依赖具体游戏。
set(CHARACTER_DIR "${GAMEKIT_ROOT}/modules/progression/character")
set(GAMEKIT_CHARACTER_YAML ON)
set(GAMEKIT_CHARACTER_API OFF)
add_subdirectory("${CHARACTER_DIR}" character_core EXCLUDE_FROM_ALL)
add_executable(character "${CHARACTER_DIR}/src/character_api.cpp" bindings/character_projection.cpp)
target_link_libraries(character PRIVATE gamekit::character_yaml)
set_target_properties(character PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(character PRIVATE
    --no-entry
    -fexceptions
    "-sMODULARIZE=1"
    "-sEXPORT_NAME=createCharacterModule"
    "-sENVIRONMENT=web,node"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sWASM_BIGINT=1"
    "-sEXPORTED_FUNCTIONS=['_character_create_context','_character_destroy_context','_character_load_template','_character_create_batch','_character_destroy','_character_get_count','_demo_character_get_snapshot_stride','_demo_character_get_snapshots','_demo_character_apply_health_delta','_demo_character_boost','_character_remove_modifiers','_malloc','_free']"
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/example.yaml@/templates/example.yaml\""
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/archer.yaml@/templates/archer.yaml\""
)
# 通用 JS Client 与 WASM 一起部署。示例页面由同级 examples 目录发布。
file(MAKE_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
foreach(file character-client.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bindings/${file}" "${GAMEKIT_WEB_SITE_DIR}/${file}" COPYONLY)
endforeach()

# 背包使用同一 SDK、独立 WASM 模块，不依赖角色模块。
set(INVENTORY_DIR "${GAMEKIT_ROOT}/modules/items/inventory")
set(GAMEKIT_INVENTORY_YAML ON)
set(GAMEKIT_INVENTORY_API OFF)
add_subdirectory("${INVENTORY_DIR}" inventory_core EXCLUDE_FROM_ALL)
add_executable(inventory "${INVENTORY_DIR}/src/inventory_api.cpp")
target_link_libraries(inventory PRIVATE gamekit::inventory_yaml)
set_target_properties(inventory PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(inventory PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createInventoryModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_inventory_create_context','_inventory_destroy_context','_inventory_register_template','_inventory_load_template','_inventory_create','_inventory_destroy','_inventory_get_info','_inventory_get_item_stride','_inventory_get_items','_inventory_add','_inventory_move_item','_inventory_remove','_inventory_split','_inventory_merge','_inventory_transfer','_malloc','_free']"
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/example.yaml@/templates/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/templates/bread.yaml\""
)
foreach(file inventory-client.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bindings/${file}" "${GAMEKIT_WEB_SITE_DIR}/${file}" COPYONLY)
endforeach()

# 装备集成场景：三模块在同一 WASM 内共享 Context，不复制游戏状态。
set(EQUIPMENT_DIR "${GAMEKIT_ROOT}/modules/items/equipment")
set(GAMEKIT_EQUIPMENT_YAML ON)
set(GAMEKIT_EQUIPMENT_API OFF)
add_subdirectory("${EQUIPMENT_DIR}" equipment_core EXCLUDE_FROM_ALL)
add_executable(equipment
    "${CHARACTER_DIR}/src/character_api.cpp" bindings/character_projection.cpp
    "${INVENTORY_DIR}/src/inventory_api.cpp"
    "${GAMEKIT_ROOT}/modules/integration/loadouts/src/loadouts.cpp" "${GAMEKIT_ROOT}/modules/integration/loadouts/src/loadout_api.cpp"
)
target_include_directories(equipment PRIVATE "${GAMEKIT_ROOT}/modules/integration/loadouts/include")
target_link_libraries(equipment PRIVATE gamekit::character_yaml gamekit::inventory_yaml gamekit::equipment_yaml)
set_target_properties(equipment PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(equipment PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createEquipmentModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_character_create_context','_character_destroy_context','_character_load_template','_character_create','_demo_character_get_snapshot_stride','_demo_character_get_snapshots','_demo_character_apply_health_delta','_demo_character_apply_stamina_delta','_inventory_create_context','_inventory_destroy_context','_inventory_register_template','_inventory_load_template','_inventory_create','_inventory_destroy','_inventory_get_info','_inventory_get_item_stride','_inventory_get_items','_inventory_add','_inventory_move_item','_inventory_remove','_inventory_split','_inventory_merge','_inventory_transfer','_equipment_create_context','_equipment_destroy_context','_equipment_load_template','_equipment_attach','_equipment_detach','_equipment_equip','_equipment_unequip','_equipment_swap','_equipment_get_loadout_stride','_equipment_get_loadout','_malloc','_free']"
    "SHELL:--embed-file \"${CHARACTER_DIR}/templates/example.yaml@/character/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/example.yaml@/inventory/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/inventory/bread.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/steel_sword.yaml@/inventory/steel_sword.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/iron_helmet.yaml@/inventory/iron_helmet.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/example.yaml@/equipment/example.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/steel_sword.yaml@/equipment/steel_sword.yaml\""
    "SHELL:--embed-file \"${EQUIPMENT_DIR}/templates/iron_helmet.yaml@/equipment/iron_helmet.yaml\""
)
foreach(file equipment-client.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bindings/${file}" "${GAMEKIT_WEB_SITE_DIR}/${file}" COPYONLY)
endforeach()

# XZ 平面筛选可独立使用，不需要构建网格或加载战斗规则。
set(SPATIAL_DIR "${GAMEKIT_ROOT}/modules/motion/spatial")
add_executable(spatial "${SPATIAL_DIR}/src/spatial_api.cpp")
target_include_directories(spatial PRIVATE "${SPATIAL_DIR}/include")
set_target_properties(spatial PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(spatial PRIVATE
    --no-entry "-sMODULARIZE=1" "-sEXPORT_NAME=createSpatialModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_spatial_query_targets','_malloc','_free']"
)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bindings/spatial-client.js" "${GAMEKIT_WEB_SITE_DIR}/spatial-client.js" COPYONLY)

# Combat 是独立计算库，组合层只传数值，不跨 WASM 实例传指针。
set(COMBAT_DIR "${GAMEKIT_ROOT}/modules/battle/combat")
set(GAMEKIT_COMBAT_YAML ON)
set(GAMEKIT_COMBAT_API OFF)
add_subdirectory("${COMBAT_DIR}" combat_core EXCLUDE_FROM_ALL)
add_executable(combat "${COMBAT_DIR}/src/combat_api.cpp" "${COMBAT_DIR}/src/combat_yaml_api.cpp")
target_link_libraries(combat PRIVATE gamekit::combat_yaml)
set_target_properties(combat PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(combat PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createCombatModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_combat_create_context','_combat_destroy_context','_combat_load_template','_combat_get_rule','_combat_calculate_hit','_combat_calculate_damage','_combat_calculate_defense','_combat_resolve_attack','_combat_resolve_attacks','_combat_get_attack_input_stride','_combat_get_attack_result_stride','_malloc','_free']"
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/example.yaml@/combat/example.yaml\""
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/armor_ratio.yaml@/combat/armor_ratio.yaml\""
)
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/bindings/combat-client.js" "${GAMEKIT_WEB_SITE_DIR}/combat-client.js" COPYONLY)

# AI 为独立算法 WASM。
set(AI_DIR "${GAMEKIT_ROOT}/modules/behavior/ai")
set(GAMEKIT_AI_YAML ON)
set(GAMEKIT_AI_API OFF)
add_subdirectory("${AI_DIR}" ai_core EXCLUDE_FROM_ALL)
add_executable(ai "${AI_DIR}/src/ai_api.cpp" "${AI_DIR}/src/ai_yaml_api.cpp")
target_link_libraries(ai PRIVATE gamekit::ai_yaml)
set_target_properties(ai PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(ai PRIVATE --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createAiModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_ai_create_context','_ai_destroy_context','_ai_load_template','_ai_get_rule','_ai_get_behaviors','_ai_calculate_perception','_ai_select_target','_ai_score_behavior','_ai_choose_action','_ai_calculate_steering','_ai_calculate_formation','_ai_decide','_ai_decide_batch','_malloc','_free']"
    "SHELL:--embed-file \"${AI_DIR}/templates/example.yaml@/ai/example.yaml\"")
set_property(TARGET ai APPEND PROPERTY LINK_DEPENDS "${AI_DIR}/templates/example.yaml")

# Economy 支持独立钱包与定价；交易复用同一 WASM 的 Inventory。
set(ECONOMY_DIR "${GAMEKIT_ROOT}/modules/trade/economy")
set(GAMEKIT_ECONOMY_YAML ON)
set(GAMEKIT_ECONOMY_API OFF)
add_subdirectory("${ECONOMY_DIR}" economy_core EXCLUDE_FROM_ALL)
add_executable(economy
    "${GAMEKIT_ROOT}/modules/integration/trade/src/trade_api.cpp"
    "${ECONOMY_DIR}/src/economy_api.cpp"
    "${INVENTORY_DIR}/src/inventory_api.cpp")
target_include_directories(economy PRIVATE "${GAMEKIT_ROOT}/modules/integration/trade/include")
target_link_libraries(economy PRIVATE gamekit::inventory_yaml gamekit::economy_yaml)
set_target_properties(economy PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}")
target_link_options(economy PRIVATE --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createEconomyModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8']"
    "-sEXPORTED_FUNCTIONS=['_economy_create_context','_economy_destroy_context','_economy_register_currency','_economy_register_market','_economy_load_template','_economy_create_wallet','_economy_destroy_wallet','_economy_get_balance','_economy_deposit','_economy_withdraw','_economy_transfer','_economy_calculate_price','_economy_quote','_economy_buy','_economy_sell','_economy_get_ledger_count','_economy_get_record_stride','_economy_get_ledger','_inventory_create_context','_inventory_destroy_context','_inventory_register_template','_inventory_load_template','_inventory_create','_inventory_get_info','_inventory_get_items','_inventory_add','_malloc','_free']"
    "SHELL:--embed-file \"${ECONOMY_DIR}/templates/example.yaml@/economy/example.yaml\""
    "SHELL:--embed-file \"${INVENTORY_DIR}/templates/bread.yaml@/economy/bread.yaml\"")
set_property(TARGET economy APPEND PROPERTY LINK_DEPENDS "${ECONOMY_DIR}/templates/example.yaml;${INVENTORY_DIR}/templates/bread.yaml")

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/rendering/art-loader.js" "${GAMEKIT_WEB_SITE_DIR}/common/rendering/art-loader.js" COPYONLY)
foreach(file bindings.mjs settings.mjs)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/input/${file}" "${GAMEKIT_WEB_SITE_DIR}/common/input/${file}" COPYONLY)
endforeach()
