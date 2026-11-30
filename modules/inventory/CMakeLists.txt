# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_inventory INTERFACE)
add_library(gamekit::inventory ALIAS gamekit_inventory)
target_compile_features(gamekit_inventory INTERFACE cxx_std_20)
target_include_directories(gamekit_inventory INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
