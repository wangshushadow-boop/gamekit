add_executable(loadout_test loadout_test.cpp)
target_link_libraries(loadout_test PRIVATE gamekit::loadouts)
add_test(NAME integration.loadouts COMMAND loadout_test)
if(TARGET gamekit_loadout_api AND TARGET gamekit::inventory_yaml)
    add_executable(loadout_api_test loadout_api_test.c)
    target_link_libraries(loadout_api_test PRIVATE gamekit_loadout_api)
    add_test(NAME integration.loadout_api COMMAND loadout_api_test
        "${GAMEKIT_ROOT}/modules/progression/character/templates/example.yaml"
        "${GAMEKIT_ROOT}/modules/items/inventory/templates/example.yaml"
        "${GAMEKIT_ROOT}/modules/items/equipment/templates/example.yaml")
    if(WIN32)
        set_property(TEST integration.loadout_api PROPERTY ENVIRONMENT
            "PATH=$<TARGET_FILE_DIR:gamekit_loadout_api>\;$<TARGET_FILE_DIR:gamekit::character_api>\;$<TARGET_FILE_DIR:gamekit::inventory_api>")
    endif()
endif()

add_executable(trade_test trade_test.cpp)
target_link_libraries(trade_test PRIVATE gamekit::trade)
add_test(NAME integration.trade COMMAND trade_test)
add_executable(trade_escrow_test trade_escrow_test.cpp)
target_link_libraries(trade_escrow_test PRIVATE gamekit::trade)
add_test(NAME integration.trade_escrow COMMAND trade_escrow_test)
if(TARGET gamekit_trade_api AND TARGET gamekit::inventory_yaml AND TARGET gamekit::economy_yaml)
    add_executable(trade_api_test trade_api_test.c)
    target_link_libraries(trade_api_test PRIVATE gamekit_trade_api)
    add_test(NAME integration.trade_api COMMAND trade_api_test
        "${GAMEKIT_ROOT}/modules/trade/economy/templates/example.yaml" "${GAMEKIT_ROOT}/modules/items/inventory/templates/bread.yaml")
    if(WIN32)
        set_property(TEST integration.trade_api PROPERTY ENVIRONMENT
            "PATH=$<TARGET_FILE_DIR:gamekit_trade_api>\;$<TARGET_FILE_DIR:gamekit::economy_api>\;$<TARGET_FILE_DIR:gamekit::inventory_api>")
    endif()
endif()

add_subdirectory(quest_rewards)
