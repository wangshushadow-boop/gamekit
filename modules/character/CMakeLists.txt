# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_character INTERFACE)
add_library(gamekit::character ALIAS gamekit_character)
target_compile_features(gamekit_character INTERFACE cxx_std_20)
target_include_directories(gamekit_character INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
