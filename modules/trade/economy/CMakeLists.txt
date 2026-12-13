add_library(gamekit_economy STATIC
    src/pricing.cpp
    src/market.cpp
    src/transaction.cpp
    src/ledger.cpp
    src/economy_manager.cpp
    src/snapshot.cpp
)
add_library(gamekit::economy ALIAS gamekit_economy)
target_compile_features(gamekit_economy PUBLIC cxx_std_20)
target_include_directories(gamekit_economy PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
set_target_properties(gamekit_economy PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(GAMEKIT_ECONOMY_YAML "Build the economy YAML loader" OFF)
option(GAMEKIT_ECONOMY_API "Build the native economy C API" ON)

add_executable(economy_demo demo/main.cpp)
target_link_libraries(economy_demo PRIVATE gamekit::economy)
add_executable(economy_benchmark tests/economy_benchmark.cpp)
target_link_libraries(economy_benchmark PRIVATE gamekit::economy)

if(GAMEKIT_ECONOMY_YAML)
    if(NOT TARGET yaml-cpp::yaml-cpp AND NOT TARGET yaml-cpp)
        find_package(yaml-cpp 0.7 CONFIG REQUIRED)
    endif()
    add_library(gamekit_economy_yaml STATIC src/template_loader.cpp)
    add_library(gamekit::economy_yaml ALIAS gamekit_economy_yaml)
    target_link_libraries(gamekit_economy_yaml PUBLIC gamekit::economy)
    target_compile_definitions(gamekit_economy_yaml INTERFACE GAMEKIT_ECONOMY_YAML)
    set_target_properties(gamekit_economy_yaml PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(TARGET yaml-cpp::yaml-cpp)
        target_link_libraries(gamekit_economy_yaml PRIVATE yaml-cpp::yaml-cpp)
    else()
        target_link_libraries(gamekit_economy_yaml PRIVATE yaml-cpp)
    endif()
    target_link_libraries(economy_demo PRIVATE gamekit::economy_yaml)
    set(economy_templates "${CMAKE_CURRENT_SOURCE_DIR}/templates")
    set(economy_example "${economy_templates}/example.yaml")
endif()

if(GAMEKIT_ECONOMY_API)
    add_library(gamekit_economy_api SHARED src/economy_api.cpp)
    add_library(gamekit::economy_api ALIAS gamekit_economy_api)
    target_include_directories(gamekit_economy_api PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(gamekit_economy_api PRIVATE gamekit::economy)
    set_target_properties(gamekit_economy_api PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    if(GAMEKIT_ECONOMY_YAML)
        target_link_libraries(gamekit_economy_api PRIVATE gamekit::economy_yaml)
        target_compile_definitions(gamekit_economy_api INTERFACE GAMEKIT_ECONOMY_YAML)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(economy_test tests/economy_test.cpp)
    target_link_libraries(economy_test PRIVATE gamekit::economy)
    add_test(NAME economy.core COMMAND economy_test)
    add_test(NAME economy.demo COMMAND economy_demo ${economy_example})
    if(GAMEKIT_ECONOMY_YAML)
        add_executable(economy_template_test tests/template_test.cpp)
        target_link_libraries(economy_template_test PRIVATE gamekit::economy_yaml)
        add_test(NAME economy.yaml COMMAND economy_template_test
            "${economy_example}" "${CMAKE_CURRENT_BINARY_DIR}/invalid_template.yaml")
    endif()
    if(GAMEKIT_ECONOMY_API)
        add_executable(economy_api_test tests/api_test.c)
        target_link_libraries(economy_api_test PRIVATE gamekit::economy_api)
        add_test(NAME economy.c_api COMMAND economy_api_test ${economy_example})
    endif()
endif()
