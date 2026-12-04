#pragma once
#include "nautilus_api.h"
#include <array>
#include <string>
#include <vector>
namespace nautilus {
// 玩家与星球的持久状态分别所有；活动星球的 Game 仍以六模块为运行时权威。
struct SavedStack {std::string definition_id;uint32_t quantity,bag_index,slot_index;uint64_t item_id=0;};
struct SavedEquipment {std::string definition_id;uint32_t slot;uint64_t item_id=0;};
struct PlayerData {
    uint64_t player_id=0,home_planet_id=0,current_planet_id=0,gold=0;
    nautilus_vec3 p{0,1,0},f{0,0,-1};
    double hp=30;
    uint32_t collection_mask=0;
    std::vector<std::string> bag_names;
    std::vector<SavedStack> stacks;
    std::vector<SavedEquipment> equipped;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
};
// 已访问星球固定其首次生成时选用的参数，运行规则另外覆盖。
struct PlanetGeneration {
    std::string world,terrain,actors;
    bool operator==(const PlanetGeneration&)const=default;
};
struct PlanetProgress {
    uint64_t saved_tick=0,friendship=0,merchant_gold=0,next_building_id=1;
    uint32_t merchant_berries=0,merchant_seeds=0,merchant_tool_stock=1;
    std::array<double,NAUTILUS_GENERATED_RESOURCES> resource_ready{};
    std::vector<nautilus_bush> bushes;
    std::vector<nautilus_building> buildings;
};
}
