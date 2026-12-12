#pragma once
#include "entity_types.hpp"
#include "nautilus_api.h"
#include "nautilus/actor/spatial_math.hpp"
#include <array>
#include <map>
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
    EntityId entity_id=0;
};
// 已访问星球固定其首次生成时选用的参数，运行规则另外覆盖。
struct PlanetGeneration {
    std::string world,terrain,actors;
    bool operator==(const PlanetGeneration&)const=default;
};
// 仓库容器句柄可重建，物品实例编号和槽位永久持久化。
struct StoredItem {
    std::string definition_id;
    uint32_t quantity=0,slot_index=0;
    uint64_t item_id=0;
};
// 建筑的归属不随星球转让。公共资产默认开放；私有/共享资产按实例授权。
// 私人资产按实例授权；组织资产通过独立组织成员关系授权。
struct BuildingAccess {
    uint64_t owner=0,revision=1,organization=0;
    uint32_t scope=NAUTILUS_ASSET_PUBLIC,level=1;
    std::map<uint64_t,uint32_t> grants;
    uint32_t permissions(uint64_t player)const noexcept{
        if(!player||scope==NAUTILUS_ASSET_SHARED)return 0;
        if(player==owner)return NAUTILUS_ASSET_ALL;
        if(scope==NAUTILUS_ASSET_PUBLIC)return NAUTILUS_ASSET_PUBLIC_RIGHTS;
        const auto i=grants.find(player);
        return i==grants.end()?0:i->second;
    }
};
struct SavedBuildingAccess {uint64_t building_id=0;BuildingAccess access;};
// 生产任务从排队到领取/取消始终使用同一个 ID；绝对时间冻结配方与产出。
struct ProductionJob {
    uint64_t job_id=0,building_id=0,initiator=0,started_at_ms=0,ready_at_ms=0,revision=1;
    uint64_t closed_at_ms=0,recipient=0;
    std::string recipe_id,input_item,output_item;
    uint32_t input_count=0,output_count=0;
    bool collective_output=false;
    uint32_t terminal=0; // 0: 未结算，CLAIMED/CANCELLED: 已结算
    uint32_t phase(uint64_t now)const noexcept{
        if(terminal)return terminal;
        return now>=ready_at_ms?NAUTILUS_FACILITY_READY:now<started_at_ms?NAUTILUS_FACILITY_QUEUED:NAUTILUS_FACILITY_RUNNING;
    }
    bool ready(uint64_t now)const noexcept{return phase(now)==NAUTILUS_FACILITY_READY;}
};
struct SavedFacility {
    uint64_t building_id=0;
    std::vector<ProductionJob> jobs;
    std::vector<StoredItem> items;
};
struct PlanetProgress {
    uint64_t saved_tick=0,friendship=0,merchant_gold=0,next_job_id=1;
    uint32_t merchant_berries=0,merchant_seeds=0,merchant_tool_stock=1;
    std::vector<SpawnIdentity> spawns;
    std::array<EntityId,NAUTILUS_GENERATED_RESOURCES> resource_ids{};
    std::array<double,NAUTILUS_GENERATED_RESOURCES> resource_ready{};
    std::vector<nautilus_bush> bushes;
    std::vector<nautilus_building> buildings;
    std::vector<SavedBuildingAccess> building_access;
    std::vector<SavedFacility> facilities;
    std::vector<ProductionJob> production_history;
};
}
