find_package(flatbuffers 25.2.10 EXACT CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
set(schema "${CMAKE_CURRENT_SOURCE_DIR}/game.fbs")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/game_generated.h"
    COMMAND flatbuffers::flatc --cpp --scoped-enums -o "${CMAKE_CURRENT_BINARY_DIR}" "${schema}"
    DEPENDS "${schema}" VERBATIM)
add_library(nautilus_wire INTERFACE)
add_custom_target(nautilus_generate_wire DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/game_generated.h")
add_dependencies(nautilus_wire nautilus_generate_wire)
target_include_directories(nautilus_wire INTERFACE "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(nautilus_wire INTERFACE flatbuffers::flatbuffers ZLIB::ZLIB)
