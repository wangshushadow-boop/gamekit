# 独立的引擎适配器，只依赖游戏公开 C ABI。
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    message(FATAL_ERROR "Godot 首版仅支持 Linux x86_64")
endif()
set(GAMEKIT_GODOT_CPP_DIR "" CACHE PATH "Local godot-cpp 4.4 source directory")
if(NOT EXISTS "${GAMEKIT_GODOT_CPP_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "缺少本地 godot-cpp 4.4；请手动获取后设置 GAMEKIT_GODOT_CPP_DIR")
endif()
add_subdirectory("${GAMEKIT_GODOT_CPP_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/godot-cpp" EXCLUDE_FROM_ALL)
add_library(nautilus_godot SHARED extension/nautilus_bridge.cpp)
target_link_libraries(nautilus_godot PRIVATE godot-cpp::template_debug nautilus_api)
set_target_properties(nautilus_godot PROPERTIES
    BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
# 只向构建目录复制 Godot 工程、原生库和现有业务模板，不污染源代码。
set(project_dir "${CMAKE_BINARY_DIR}/godot/nautilus")
add_custom_target(nautilus_godot_project ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${project_dir}/bin"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/project" "${project_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:nautilus_godot>" "${project_dir}/bin/"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:nautilus_api>" "${project_dir}/bin/"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${GAMEKIT_ROOT}/games/nautilus/templates" "${project_dir}/data/templates"
    COMMAND ${CMAKE_COMMAND} -E copy "${GAMEKIT_ROOT}/games/nautilus/world.yaml" "${project_dir}/data/world.yaml"
    COMMAND ${CMAKE_COMMAND} -E copy "${GAMEKIT_ROOT}/modules/combat/templates/example.yaml" "${project_dir}/data/combat.yaml"
    DEPENDS nautilus_godot nautilus_api VERBATIM)
