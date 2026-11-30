# Placeholder; replace with a real library when implementation begins.
add_library(gamekit_equipment INTERFACE)
add_library(gamekit::equipment ALIAS gamekit_equipment)
target_compile_features(gamekit_equipment INTERFACE cxx_std_20)
target_include_directories(gamekit_equipment INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
