add_executable(loadout_benchmark loadout_benchmark.cpp)
target_link_libraries(loadout_benchmark PRIVATE gamekit::loadouts)

add_executable(trade_benchmark trade_benchmark.cpp)
target_link_libraries(trade_benchmark PRIVATE gamekit::trade)

add_executable(assets_stress assets_stress.cpp)
target_link_libraries(assets_stress PRIVATE gamekit::loadouts gamekit::trade)
add_test(NAME stress.asset_conservation COMMAND assets_stress 128 3)

add_executable(escrow_stress escrow_stress.cpp)
target_link_libraries(escrow_stress PRIVATE gamekit::trade)
add_test(NAME stress.escrow_conservation COMMAND escrow_stress)
