cmake_minimum_required(VERSION 3.20)
project(GameKitWebDemo LANGUAGES CXX)
if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "请使用 emcmake 配置 Web Demo")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 保留 YAML 解析和核心错误处理所需的异常支持。
add_compile_options(-fexceptions)
include(FetchContent)
set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml_cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG 0.8.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(yaml_cpp)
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
