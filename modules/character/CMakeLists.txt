add_library(gamekit_character STATIC
    src/attributes.cpp
    src/modifiers.cpp
    src/resources.cpp
    src/character_manager.cpp
)
add_library(gamekit::character ALIAS gamekit_character)
target_compile_features(gamekit_character PUBLIC cxx_std_20)
target_include_directories(gamekit_character PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
set_target_properties(gamekit_character PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(character_benchmark tests/character_benchmark.cpp)
target_link_libraries(character_benchmark PRIVATE gamekit::character)
if(BUILD_TESTING)
    add_executable(character_test tests/character_test.cpp)
    target_link_libraries(character_test PRIVATE gamekit::character)
    add_test(NAME character.core COMMAND character_test)
endif()

option(GAMEKIT_CHARACTER_YAML "Build the character YAML loader" ON)
if(NOT GAMEKIT_CHARACTER_YAML)
    return()
endif()

# Web 工程已装配本地 yaml-cpp，原生工程使用已安装的包。
if(NOT TARGET yaml-cpp::yaml-cpp AND NOT TARGET yaml-cpp)
    find_package(yaml-cpp 0.7 CONFIG REQUIRED)
endif()
add_library(gamekit_character_yaml STATIC src/template_loader.cpp)
add_library(gamekit::character_yaml ALIAS gamekit_character_yaml)
target_link_libraries(gamekit_character_yaml PUBLIC gamekit::character)
set_target_properties(gamekit_character_yaml PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(gamekit_character_yaml PRIVATE yaml-cpp::yaml-cpp)
else()
    target_link_libraries(gamekit_character_yaml PRIVATE yaml-cpp)
endif()

add_executable(character_demo demo/main.cpp)
target_link_libraries(character_demo PRIVATE gamekit::character_yaml)
if(BUILD_TESTING)
    add_test(NAME character.demo COMMAND character_demo "${CMAKE_CURRENT_SOURCE_DIR}/templates")
    add_executable(character_template_test tests/template_test.cpp)
    target_link_libraries(character_template_test PRIVATE gamekit::character_yaml)
    add_test(NAME character.yaml COMMAND character_template_test
        "${CMAKE_CURRENT_SOURCE_DIR}/templates"
        "${CMAKE_CURRENT_BINARY_DIR}/invalid_template.yaml")
endif()

option(GAMEKIT_CHARACTER_API "Build the native character C API" ON)
if(GAMEKIT_CHARACTER_API)
    add_library(gamekit_character_api SHARED src/character_api.cpp)
    add_library(gamekit::character_api ALIAS gamekit_character_api)
    target_link_libraries(gamekit_character_api PRIVATE gamekit::character_yaml)
    target_include_directories(gamekit_character_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    set_target_properties(gamekit_character_api PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    if(BUILD_TESTING)
        add_executable(character_api_test tests/character_api_test.c)
        target_link_libraries(character_api_test PRIVATE gamekit::character_api)
        add_test(NAME character.c_api COMMAND character_api_test "${CMAKE_CURRENT_SOURCE_DIR}/templates/example.yaml")
    endif()
endif()
