#pragma once
#include "nautilus_api.h"
#include <array>
#include <vector>
namespace nautilus {
// 玩家与星球的持久状态分别所有；活动星球的 Game 仍以六模块为运行时权威。
struct PlayerData {
    uint64_t player_id=0,home_planet_id=0,current_planet_id=0,gold=0;
    nautilus_vec3 p{0,1,0},f{0,0,-1};
    double hp=30;
    uint32_t berries=0,seeds=0,wood=0,stone=0,benches=0,cabins=0,tool_owned=0,tool_equipped=0,collection_mask=0;
};
struct PlanetProgress {
    uint64_t saved_tick=0,friendship=0,merchant_gold=0,next_building_id=1;
    uint32_t merchant_berries=0,merchant_seeds=0,merchant_tool_stock=1;
    std::array<double,NAUTILUS_GENERATED_RESOURCES> resource_ready{};
    std::vector<nautilus_bush> bushes;
    std::vector<nautilus_building> buildings;
};
}
