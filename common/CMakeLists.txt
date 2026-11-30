add_library(gamekit_common INTERFACE)
add_library(gamekit::common ALIAS gamekit_common)
target_compile_features(gamekit_common INTERFACE cxx_std_20)
target_include_directories(gamekit_common INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
