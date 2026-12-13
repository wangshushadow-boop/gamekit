# 单独的战斗场景：野兽可攻击，没有随机人形敌人干扰定点测试。
# 实际产品配置仍由 local_players、combatants、home_facilities 等用例加载。
set(SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/combat_scenario")
file(COPY "${DATA_DIR}/config" "${DATA_DIR}/combat.yaml" DESTINATION "${SCENARIO}")
file(READ "${DATA_DIR}/config/world/world.yaml" world)
string(REGEX REPLACE "\nreach: [0-9.]+" "\nreach: 2.6" world "${world}")
file(WRITE "${SCENARIO}/config/world/world.yaml" "${world}")
file(WRITE "${SCENARIO}/config/world/spawns.yaml" "schema_version: 1\nactors: []\n")
foreach(kind rabbit beast)
    file(READ "${DATA_DIR}/config/actors/characters/${kind}.yaml" actor)
    string(REPLACE "faction: wildlife" "faction: raiders" actor "${actor}")
    file(WRITE "${SCENARIO}/config/actors/characters/${kind}.yaml" "${actor}")
endforeach()
file(READ "${DATA_DIR}/config/items/equipment/catalog.yaml" gear)
string(REGEX REPLACE "(definition_id: nautilus_(sword|shield|helmet|chest|leggings|boots|ring),[^\n]*starter_equip: )false" "\\1true" gear "${gear}")
file(WRITE "${SCENARIO}/config/items/equipment/catalog.yaml" "${gear}")

# 战斗反馈用例需要确定的三个初始动物，避免产品配置中的随机敌人干扰指定猎手。
set(FEEDBACK_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/feedback_scenario")
file(COPY "${SCENARIO}/config" "${SCENARIO}/combat.yaml" DESTINATION "${FEEDBACK_SCENARIO}")
string(REGEX REPLACE "\nwild_rabbits: [0-9]+" "\nwild_rabbits: 0" feedback_world "${world}")
string(REGEX REPLACE "\nwild_beasts: [0-9]+" "\nwild_beasts: 0" feedback_world "${feedback_world}")
file(WRITE "${FEEDBACK_SCENARIO}/config/world/world.yaml" "${feedback_world}")

# 和平回归使用实际中立动物阵营和完整野生种群，不复用人为敌对的战斗配置。
set(NEUTRAL_SCENARIO "${CMAKE_CURRENT_BINARY_DIR}/neutral_scenario")
file(COPY "${DATA_DIR}/config" "${DATA_DIR}/combat.yaml" DESTINATION "${NEUTRAL_SCENARIO}")
file(WRITE "${NEUTRAL_SCENARIO}/config/world/spawns.yaml" "schema_version: 1\nactors: []\n")
