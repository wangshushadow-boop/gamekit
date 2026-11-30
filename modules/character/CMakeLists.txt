# YAML 解析使用 yaml-cpp（MIT）；不自行实现 YAML 语法。
find_package(yaml-cpp 0.7 CONFIG REQUIRED)
add_library(gamekit_character STATIC
    src/character_manager.cpp
    src/template_loader.cpp
)
add_library(gamekit::character ALIAS gamekit_character)
target_compile_features(gamekit_character PUBLIC cxx_std_20)
target_include_directories(gamekit_character PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
set_target_properties(gamekit_character PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(gamekit_character PRIVATE yaml-cpp::yaml-cpp)
else()
    target_link_libraries(gamekit_character PRIVATE yaml-cpp)
endif()

# 原生引擎共用动态库；WASM 编译同一份 character_api.cpp。
add_library(gamekit_character_api SHARED src/character_api.cpp)
add_library(gamekit::character_api ALIAS gamekit_character_api)
target_link_libraries(gamekit_character_api PRIVATE gamekit::character)
target_include_directories(gamekit_character_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
set_target_properties(gamekit_character_api PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

add_executable(character_demo demo/main.cpp)
target_link_libraries(character_demo PRIVATE gamekit::character)
add_executable(character_benchmark benchmarks/character_benchmark.cpp)
target_link_libraries(character_benchmark PRIVATE gamekit::character)

if(BUILD_TESTING)
    add_executable(character_api_test tests/character_api_test.c)
    target_link_libraries(character_api_test PRIVATE gamekit::character_api)
    add_test(NAME character.c_api COMMAND character_api_test "${CMAKE_CURRENT_SOURCE_DIR}/templates/example.yaml")

    add_executable(character_test tests/character_test.cpp)
    target_link_libraries(character_test PRIVATE gamekit::character)
    add_test(NAME character.core COMMAND character_test)

    add_executable(character_template_test tests/template_test.cpp)
    target_link_libraries(character_template_test PRIVATE gamekit::character)
    add_test(NAME character.yaml COMMAND character_template_test
        "${CMAKE_CURRENT_SOURCE_DIR}/templates"
        "${CMAKE_CURRENT_BINARY_DIR}/invalid_template.yaml")
    add_test(NAME character.demo COMMAND character_demo
        "${CMAKE_CURRENT_SOURCE_DIR}/templates")
endif()
