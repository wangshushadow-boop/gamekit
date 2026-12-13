# 独立的引擎适配器，只依赖游戏公开 C ABI。
if(NOT CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux)$" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR "Nautilus Godot 需要 Windows 或 Linux x86_64")
endif()
set(GAMEKIT_GODOT_CPP_DIR "" CACHE PATH "Local godot-cpp 10 source directory")
if(NOT EXISTS "${GAMEKIT_GODOT_CPP_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "缺少本地 godot-cpp 10；请手动获取后设置 GAMEKIT_GODOT_CPP_DIR")
endif()
set(GODOTCPP_API_VERSION "4.7" CACHE STRING "Target Godot API")
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/binding_profile.json" CACHE FILEPATH "Bridge classes")
if(WIN32)
    set(GODOTCPP_USE_STATIC_CPP OFF CACHE BOOL "Use the same runtime as yaml-cpp")
endif()
add_subdirectory("${GAMEKIT_GODOT_CPP_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/godot-cpp" EXCLUDE_FROM_ALL)
add_library(nautilus_godot SHARED extension/nautilus_bridge.cpp)
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja")
    set_property(SOURCE extension/nautilus_bridge.cpp APPEND PROPERTY OBJECT_DEPENDS
        "${GAMEKIT_ROOT}/games/nautilus/include/nautilus/nautilus_api.h")
endif()
find_package(yaml-cpp 0.7 CONFIG REQUIRED)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(nautilus_godot PRIVATE yaml-cpp::yaml-cpp)
else()
    target_link_libraries(nautilus_godot PRIVATE yaml-cpp)
endif()
target_link_libraries(nautilus_godot PRIVATE nautilus_wire godot::cpp nautilus_api)
# 扩展只向宿主公开初始化入口；godot-cpp 与业务实现符号不得污染宿主进程。
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(bridge_exports "${CMAKE_CURRENT_SOURCE_DIR}/nautilus_godot.exports")
    target_link_options(nautilus_godot PRIVATE "LINKER:--version-script=${bridge_exports}")
    set_property(TARGET nautilus_godot APPEND PROPERTY LINK_DEPENDS "${bridge_exports}")
endif()
target_include_directories(nautilus_godot PRIVATE "${GAMEKIT_ROOT}/adapters/godot/common")
set_target_properties(nautilus_godot PROPERTIES
    BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
# 只向构建目录复制 Godot 工程、原生库和现有业务模板，不污染源代码。
set(project_dir "${CMAKE_BINARY_DIR}/godot/nautilus")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(NODE_EXECUTABLE node REQUIRED)
set(GAMEKIT_GODOT_ART_TOOLS "${GAMEKIT_ROOT}/build/deps/godot-art" CACHE PATH "Local glTF conversion dependencies")
set(GAMEKIT_WEBRTC_DIR "${GAMEKIT_ROOT}/build/deps/webrtc/addons/webrtc_native" CACHE PATH "Godot WebRTC native extension directory")
if(NOT EXISTS "${GAMEKIT_WEBRTC_DIR}/webrtc_native.gdextension")
    message(FATAL_ERROR "请将 webrtc-native 1.2.2-stable 解压至 build/deps/webrtc，或指定 GAMEKIT_WEBRTC_DIR")
endif()
add_custom_target(nautilus_godot_project ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAMEKIT_WEBRTC_DIR}" "${project_dir}/addons/webrtc_native"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${project_dir}/bin"
    COMMAND ${CMAKE_COMMAND} -E rm -f "${project_dir}/main.tscn" "${project_dir}/main.gd" "${project_dir}/ui/start_menu.gd"
    COMMAND ${CMAKE_COMMAND} -E rm -f "${project_dir}/lan/guest_listener.gd" "${project_dir}/lan/udp_relay.gd" "${project_dir}/lan/web_guest.gd" "${project_dir}/lan/web_motion.gd"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/project" "${project_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAMEKIT_ROOT}/assets/ui/cursors/nautilus" "${project_dir}/ui/cursors"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAMEKIT_ROOT}/adapters/godot/common/input" "${project_dir}/input"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/input_defaults.yaml" "${project_dir}/input/defaults.yaml"
    COMMAND ${CMAKE_COMMAND} -E copy "${GAMEKIT_ROOT}/games/nautilus/config/gear_visual.yaml" "${project_dir}/gear_visual.yaml"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:nautilus_godot>" "${project_dir}/bin/"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:nautilus_api>" "${project_dir}/bin/"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAMEKIT_ROOT}/games/nautilus/templates" "${project_dir}/data/templates"
    COMMAND ${CMAKE_COMMAND} -E copy "${GAMEKIT_ROOT}/games/nautilus/world.yaml" "${project_dir}/data/world.yaml"
    COMMAND ${CMAKE_COMMAND} -E copy "${GAMEKIT_ROOT}/modules/battle/combat/templates/example.yaml" "${project_dir}/data/combat.yaml"
    COMMAND "${Python3_EXECUTABLE}" "${GAMEKIT_ROOT}/scripts/prepare_assets.py" --scene-assets --output "${CMAKE_CURRENT_BINARY_DIR}/source-art"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/fern" "${project_dir}/art/fern"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/coast_sand" "${project_dir}/art/coast_sand"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/desert_sand" "${project_dir}/art/desert_sand"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/powder_snow" "${project_dir}/art/powder_snow"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/worn_snow" "${project_dir}/art/worn_snow"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/lake_ice" "${project_dir}/art/lake_ice"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/snow_pine" "${project_dir}/art/snow_pine"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/snow_rock" "${project_dir}/art/snow_rock"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/sandstone" "${project_dir}/art/sandstone"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/cactus" "${project_dir}/art/cactus"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/palms" "${project_dir}/art/palms"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/ocean_normal" "${project_dir}/art/ocean_normal"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_BINARY_DIR}/source-art/forest_floor" "${project_dir}/art/forest_floor"
    COMMAND "${NODE_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare_models.cjs" "${GAMEKIT_GODOT_ART_TOOLS}" "${CMAKE_CURRENT_BINARY_DIR}/source-art" "${project_dir}/art"
    COMMAND ${CMAKE_COMMAND} "-DPROJECT_DIR=${project_dir}" -P "${CMAKE_CURRENT_SOURCE_DIR}/prepare_extensions.cmake"
    DEPENDS nautilus_godot nautilus_api VERBATIM)

if(WIN32)
    set(GAMEKIT_GODOT_EXECUTABLE "" CACHE FILEPATH "Godot 4.7.2 console executable")
    set(GAMEKIT_GODOT_RELEASE_TEMPLATE "" CACHE FILEPATH "Optional Godot 4.7.2 Windows release template")
    set(dist "${CMAKE_BINARY_DIR}/dist")
    configure_file(export_presets.cfg.in "${project_dir}/export_presets.cfg" @ONLY)
    if(GAMEKIT_GODOT_EXECUTABLE)
        add_custom_target(nautilus_windows
            COMMAND ${CMAKE_COMMAND} -E make_directory "${dist}"
            COMMAND "${GAMEKIT_GODOT_EXECUTABLE}" --headless --path "${project_dir}" --editor --import
            COMMAND "${GAMEKIT_GODOT_EXECUTABLE}" --headless --path "${project_dir}" --export-release Windows "${dist}/Nautilus.exe"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${project_dir}/data" "${dist}/data"
            COMMAND ${CMAKE_COMMAND} -E copy "${project_dir}/art/CREDITS.md" "${dist}/CREDITS.md"
            DEPENDS nautilus_godot_project VERBATIM)
        add_custom_target(nautilus_local_windows
            COMMAND "${GAMEKIT_GODOT_EXECUTABLE}" --headless --path "${project_dir}"
                    --script res://lan/bake.gd -- "${CMAKE_BINARY_DIR}/lan-poses.txt"
            DEPENDS nautilus_windows VERBATIM)
    endif()
endif()
