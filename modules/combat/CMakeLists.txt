# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_combat INTERFACE)
add_library(gamekit::combat ALIAS gamekit_combat)
target_compile_features(gamekit_combat INTERFACE cxx_std_20)
target_include_directories(gamekit_combat INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
