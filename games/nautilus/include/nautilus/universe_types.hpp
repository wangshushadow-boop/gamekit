#pragma once
#include "nautilus_api.h"
#include "nautilus/actor/spatial_math.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace nautilus {
// 私人角色资产与地表专用进度分别保存。
struct SavedStack {std::string definition_id;uint32_t quantity,bag_index,slot_index;uint64_t item_id=0;};
struct SavedEquipment {std::string definition_id;uint32_t slot;uint64_t item_id=0;};
struct SavedPlayerMotion {
    double height_m=0,vertical_speed_mps=0,support_offset_m=0;
    bool air_jump_ready=false;
};
struct SurfacePose {Pose pose;SavedPlayerMotion motion;};
// 角色私人数据不含宇宙、场景、控制者或所有权。
struct CharacterData {
    uint64_t gold=0;
    // 容量属于角色的实际资产，不随目标星球的配置或重新登录改变。
    uint32_t bag_slots=0;
    uint64_t bag_weight_g=0;
    double hp=30;
    uint32_t collection_mask=0;
    std::vector<std::string> bag_names;
    std::vector<SavedStack> stacks;
    std::vector<SavedEquipment> equipped;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
    std::optional<double> stamina;
};
// 已访问星球固定其首次生成时选用的参数，运行规则另外覆盖。
struct PlanetGeneration {
    std::string world,terrain,actors;
    bool operator==(const PlanetGeneration&)const=default;
};
// 仓库槽位在星球内持久化，容器和物品的运行时句柄由活动会话分配。
struct StoredItem {
    std::string definition_id;
    uint32_t quantity=0,slot_index=0;
};
// 空设施仅有建筑实例。种植与生产任务使用绝对完成时间，离开星球也能继续。
struct SavedFacility {
    uint64_t building_id=0;
    std::string task_id;
    uint64_t ready_at_ms=0;
    std::vector<StoredItem> items;
};
struct PlanetProgress {
    uint64_t saved_tick=0,friendship=0,merchant_gold=0,next_building_id=1;
    uint32_t merchant_berries=0,merchant_seeds=0,merchant_tool_stock=1;
    std::array<double,NAUTILUS_GENERATED_RESOURCES> resource_ready{};
    std::vector<nautilus_bush> bushes;
    std::vector<nautilus_building> buildings;
    std::vector<SavedFacility> facilities;
};
}
