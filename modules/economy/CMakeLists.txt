# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_economy INTERFACE)
add_library(gamekit::economy ALIAS gamekit_economy)
target_compile_features(gamekit_economy INTERFACE cxx_std_20)
target_include_directories(gamekit_economy INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
