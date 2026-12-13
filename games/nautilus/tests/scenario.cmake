# 测试只改正式配置的确定性输入，目录与产品包一致。
set(SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/combat_scenario")
set(FEEDBACK_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/feedback_scenario")
set(NEUTRAL_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/neutral_scenario")
set(spawn_file "config/definitions/spawns/spawns.yaml")
file(READ "${DATA_DIR}/${spawn_file}" spawns)
string(REGEX REPLACE "\n      - definition_id: nautilus_raider.*$" "\n" spawns "${spawns}")
foreach(dir IN ITEMS "${NEUTRAL_SCENARIO}" "${SCENARIO}")
    file(COPY "${DATA_DIR}/config" DESTINATION "${dir}")
    file(WRITE "${dir}/${spawn_file}" "${spawns}")
endforeach()

# 战斗用例中的野兽可攻击，开局穿戴固定装备。
file(READ "${DATA_DIR}/config/behavior.yaml" behavior)
string(REGEX REPLACE "reach: [0-9.]+" "reach: 2.6" behavior "${behavior}")
file(WRITE "${SCENARIO}/config/behavior.yaml" "${behavior}")
file(READ "${DATA_DIR}/config/definitions/actors/monsters.yaml" actor)
string(REPLACE "faction: wildlife" "faction: raiders" actor "${actor}")
file(WRITE "${SCENARIO}/config/definitions/actors/monsters.yaml" "${actor}")
file(READ "${DATA_DIR}/config/definitions/items/gear.yaml" gear)
string(REGEX REPLACE "(- id: nautilus_(sword|shield|helmet|chest|leggings|boots|ring)[^\n]*\n[^\n]*\n[^\n]*\n[^\n]*\n[^\n]*\n    starter_equip: )false" "\\1true" gear "${gear}")
file(WRITE "${SCENARIO}/config/definitions/items/gear.yaml" "${gear}")

# 战斗反馈场景保留初始三只动物。
file(COPY "${SCENARIO}/config" DESTINATION "${FEEDBACK_SCENARIO}")
string(REGEX REPLACE "\n      - definition_id: nautilus_rabbit[^\n]*\n        count:.*$" "\n" feedback "${spawns}")
file(WRITE "${FEEDBACK_SCENARIO}/${spawn_file}" "${feedback}")

# 预测纠正需要一次真实冲撞就触发硬直，单独降低玩家韧性，不改其他场景。
set(PREDICTION_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/prediction_scenario")
file(COPY "${FEEDBACK_SCENARIO}/config" DESTINATION "${PREDICTION_SCENARIO}")
set(player_file "config/definitions/actors/players.yaml")
file(READ "${DATA_DIR}/${player_file}" players)
string(REGEX REPLACE "poise: [0-9.]+" "poise: 1.0" players "${players}")
file(WRITE "${PREDICTION_SCENARIO}/${player_file}" "${players}")
