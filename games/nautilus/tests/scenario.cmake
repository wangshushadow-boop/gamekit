# 测试只改正式配置的确定性输入，目录与产品包一致。
set(SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/combat_scenario")
set(FEEDBACK_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/feedback_scenario")
set(NEUTRAL_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/neutral_scenario")
file(READ "${DATA_DIR}/config/runtime.yaml" runtime)
string(REGEX REPLACE "\n  actors:.*$" "\n  actors: []\n" runtime "${runtime}")
foreach(dir IN ITEMS "${NEUTRAL_SCENARIO}" "${SCENARIO}")
    file(COPY "${DATA_DIR}/config" DESTINATION "${dir}")
    file(WRITE "${dir}/config/runtime.yaml" "${runtime}")
endforeach()

# 战斗用例中的野兽可攻击，开局穿戴固定装备。
file(READ "${DATA_DIR}/config/behavior.yaml" behavior)
string(REGEX REPLACE "reach: [0-9.]+" "reach: 2.6" behavior "${behavior}")
file(WRITE "${SCENARIO}/config/behavior.yaml" "${behavior}")
file(READ "${DATA_DIR}/config/progression.yaml" actor)
string(REPLACE "faction: wildlife" "faction: raiders" actor "${actor}")
file(WRITE "${SCENARIO}/config/progression.yaml" "${actor}")
file(READ "${DATA_DIR}/config/items.yaml" gear)
string(REGEX REPLACE "(- definition_id: nautilus_(sword|shield|helmet|chest|leggings|boots|ring)[^\n]*\n[^\n]*\n[^\n]*\n[^\n]*\n[^\n]*\n      starter_equip: )false" "\\1true" gear "${gear}")
file(WRITE "${SCENARIO}/config/items.yaml" "${gear}")

# 战斗反馈场景保留初始三只动物。
file(COPY "${SCENARIO}/config" DESTINATION "${FEEDBACK_SCENARIO}")
string(REGEX REPLACE "(wild_(rabbits|beasts): )[0-9]+" "\\10" feedback "${runtime}")
file(WRITE "${FEEDBACK_SCENARIO}/config/runtime.yaml" "${feedback}")
