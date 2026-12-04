# 独立游戏业务 WASM：直接链接 Game Kit C++ 核心，只有游戏级 C API 导出。
set(NAUTILUS_DIR "${GAMEKIT_ROOT}/games/nautilus")
# 游戏自行选择核心模块，不借用通用适配目录中的变量。
set(CHARACTER_DIR "${GAMEKIT_ROOT}/modules/character")
set(INVENTORY_DIR "${GAMEKIT_ROOT}/modules/inventory")
set(EQUIPMENT_DIR "${GAMEKIT_ROOT}/modules/equipment")
set(COMBAT_DIR "${GAMEKIT_ROOT}/modules/combat")
set(AI_DIR "${GAMEKIT_ROOT}/modules/ai")
set(ECONOMY_DIR "${GAMEKIT_ROOT}/modules/economy")
include("${NAUTILUS_DIR}/sources.cmake")
list(TRANSFORM NAUTILUS_SOURCES PREPEND "${NAUTILUS_DIR}/")
add_executable(nautilus
    ${NAUTILUS_SOURCES} "${NAUTILUS_DIR}/src/nautilus_api.cpp"
    "${CHARACTER_DIR}/src/character_manager.cpp" "${CHARACTER_DIR}/src/template_loader.cpp"
    "${INVENTORY_DIR}/src/inventory_manager.cpp" "${INVENTORY_DIR}/src/template_loader.cpp"
    "${EQUIPMENT_DIR}/src/equipment_manager.cpp" "${EQUIPMENT_DIR}/src/template_loader.cpp"
    "${COMBAT_DIR}/src/combat_calculator.cpp" "${COMBAT_DIR}/src/template_loader.cpp"
    "${AI_DIR}/src/ai_calculator.cpp" "${AI_DIR}/src/template_loader.cpp"
    "${ECONOMY_DIR}/src/economy_manager.cpp" "${ECONOMY_DIR}/src/template_loader.cpp"
)
target_include_directories(nautilus PRIVATE "${GAMEKIT_ROOT}/common/include" "${NAUTILUS_DIR}/include" "${CHARACTER_DIR}/include" "${INVENTORY_DIR}/include" "${EQUIPMENT_DIR}/include" "${COMBAT_DIR}/include" "${AI_DIR}/include" "${ECONOMY_DIR}/include" "${GAMEKIT_ROOT}/modules/action/include")
target_link_libraries(nautilus PRIVATE yaml-cpp::yaml-cpp)
set_target_properties(nautilus PROPERTIES SUFFIX ".js" RUNTIME_OUTPUT_DIRECTORY "${GAMEKIT_WEB_SITE_DIR}/nautilus")
target_link_options(nautilus PRIVATE
    --no-entry -fexceptions "-sMODULARIZE=1" "-sEXPORT_NAME=createNautilusModule"
    "-sENVIRONMENT=web,node" "-sALLOW_MEMORY_GROWTH=1" "-sWASM_BIGINT=1"
    "-sEXPORTED_RUNTIME_METHODS=['HEAPU8','FS','UTF8ToString','addFunction','removeFunction']" "-sALLOW_TABLE_GROWTH=1"
    "-sEXPORTED_FUNCTIONS=['_nautilus_tuning_error','_nautilus_apply_rules','_nautilus_apply_tuning','_nautilus_set_spatial_query','_nautilus_set_motion_provider','_nautilus_set_pose_sampler','_nautilus_equip_item','_nautilus_unequip_slot','_nautilus_move_item','_nautilus_rename_bag','_nautilus_destroy','_nautilus_submit_input','_nautilus_update','_nautilus_set_profiling','_nautilus_get_performance','_nautilus_set_focus_actor','_nautilus_get_lod','_nautilus_pause','_nautilus_get_snapshot','_nautilus_get_actors','_nautilus_get_combat_actors','_nautilus_get_arrows','_nautilus_get_bag_names','_nautilus_get_player_attributes','_nautilus_get_inventory_revision','_nautilus_get_player_inventory','_nautilus_gear_count','_nautilus_get_gear_info','_nautilus_get_equipped_gears','_nautilus_bind_quickslot_item','_nautilus_get_instance_quickbar','_nautilus_get_bushes','_nautilus_read_events','_nautilus_get_shop','_nautilus_get_home','_nautilus_get_buildings','_nautilus_get_build_option','_nautilus_is_construction_tool_equipped','_nautilus_preview_building','_nautilus_craft_building','_nautilus_place_building','_nautilus_remove_building','_nautilus_get_facility','_nautilus_get_home_process','_nautilus_get_warehouse_items','_nautilus_facility_action','_nautilus_get_planet','_nautilus_get_terrain','_nautilus_get_resources','_nautilus_get_scenery','_nautilus_create_universe','_nautilus_get_universe','_nautilus_get_planets','_nautilus_get_weather','_nautilus_travel','_nautilus_save_universe','_nautilus_restore_universe','_malloc','_free']"
    "SHELL:--embed-file \"${NAUTILUS_DIR}/world.yaml@/nautilus/world.yaml\""
    "SHELL:--embed-file \"${NAUTILUS_DIR}/templates@/nautilus/templates\""
    "SHELL:--embed-file \"${COMBAT_DIR}/templates/example.yaml@/nautilus/combat.yaml\""
)
# 模板变更时重新链接嵌入资源。
file(GLOB_RECURSE NAUTILUS_TEMPLATES CONFIGURE_DEPENDS "${NAUTILUS_DIR}/templates/*.yaml")
set_property(TARGET nautilus APPEND PROPERTY LINK_DEPENDS "${NAUTILUS_DIR}/world.yaml;${COMBAT_DIR}/templates/example.yaml;${NAUTILUS_TEMPLATES}")
foreach(file index.html style.css tuning.js main.js view.js combat-pose.js nautilus-client.js planet-view.js planet-menu.js art.js star-map.js weather-view.js camera.js universe-view.js planet-lod.mjs config/camera.yaml ui/layout.js ui/home-panel.js ui/responsive.css input/mouse.js character-visual.js ui/icons.js ui/character-panel.js ui/character-preview.js)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/${file}" "${GAMEKIT_WEB_SITE_DIR}/nautilus/${file}" COPYONLY)
endforeach()

# 两端使用同一份默认键位，不引入运行时 YAML 依赖。
configure_file("${NAUTILUS_DIR}/config/input.yaml" "${GAMEKIT_WEB_SITE_DIR}/nautilus/config/input.yaml" COPYONLY)
foreach(file bindings.mjs settings.mjs)
    configure_file("${GAMEKIT_ROOT}/adapters/threejs/common/input/${file}" "${GAMEKIT_WEB_SITE_DIR}/common/input/${file}" COPYONLY)
endforeach()

foreach(file segment-query.mjs surface-motion.mjs)
    configure_file("${GAMEKIT_ROOT}/adapters/threejs/common/spatial/${file}" "${GAMEKIT_WEB_SITE_DIR}/common/spatial/${file}" COPYONLY)
endforeach()

configure_file("${NAUTILUS_DIR}/config/gear_visual.yaml" "${GAMEKIT_WEB_SITE_DIR}/nautilus/config/gear_visual.yaml" COPYONLY)

# 两端共享原始光标图，不复制维护第二套资源。
foreach(file arrow point grab grabbing)
    configure_file("${GAMEKIT_ROOT}/assets/ui/cursors/nautilus/${file}.svg" "${GAMEKIT_WEB_SITE_DIR}/nautilus/ui/cursors/${file}.svg" COPYONLY)
endforeach()

# 复用现有 Godot 图标源，新增目录 icon ID 只需添加同名 SVG，不再修改 Web JS。
file(GLOB NAUTILUS_ITEM_ICONS CONFIGURE_DEPENDS "${GAMEKIT_ROOT}/adapters/godot/nautilus/project/ui/item_icons/*.svg")
foreach(file IN LISTS NAUTILUS_ITEM_ICONS)
    get_filename_component(icon_name "${file}" NAME)
    configure_file("${file}" "${GAMEKIT_WEB_SITE_DIR}/nautilus/ui/item_icons/${icon_name}" COPYONLY)
endforeach()
