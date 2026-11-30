# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_ai INTERFACE)
add_library(gamekit::ai ALIAS gamekit_ai)
target_compile_features(gamekit_ai INTERFACE cxx_std_20)
target_include_directories(gamekit_ai INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
