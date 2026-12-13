#pragma once
#include "gamekit/access_control/policy.hpp"
#include "gamekit/production/job.hpp"
#include "entity_types.hpp"
#include "planet.hpp"
#include "nautilus_api.h"
#include "nautilus/geometry.hpp"
#include "nautilus/ecs/components/quest.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace nautilus {
// 增量存档与发布共用写入范围。涉及场景的操作同时保存发起角色。
enum class AssetWriteScope:uint32_t {character,character_and_scene,organizations};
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
    std::string definition_id,faction;
    uint64_t gold=0;
    // 容量属于角色的实际资产，不随目标星球的配置或重新登录改变。
    uint32_t bag_slots=0;
    uint64_t bag_weight_g=0;
    double hp=30;
    uint32_t collection_mask=0;
    QuestRewards quest_rewards;
    std::vector<std::string> bag_names;
    std::vector<SavedStack> stacks;
    std::vector<SavedEquipment> equipped;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots{};
    std::optional<double> stamina;
    EntityId entity_id=0;
};
// 已访问星球固定其首次生成时选用的参数，运行规则另外覆盖。
struct PlanetGeneration {
    std::string world,actors;
    TerrainProfile terrain;
    EcosystemProfile ecosystem;
    bool operator==(const PlanetGeneration&)const=default;
};
// 仓库容器句柄可重建，物品实例编号和槽位永久持久化。
struct StoredItem {
    std::string definition_id;
    uint32_t quantity=0,slot_index=0;
    uint64_t item_id=0;
};
// 权限位与数量上限由游戏定义。等级和权限变更共享同一个建筑修订号。
namespace acl = gamekit::access_control;
inline constexpr acl::AccessRules building_rules{
    NAUTILUS_ASSET_ALL, NAUTILUS_ASSET_PUBLIC_RIGHTS, NAUTILUS_ASSET_PUBLIC_RIGHTS, NAUTILUS_ASSET_MANAGE, 128
};
static_assert(static_cast<uint32_t>(acl::AccessScope::public_access)==NAUTILUS_ASSET_PUBLIC &&
              static_cast<uint32_t>(acl::AccessScope::private_access)==NAUTILUS_ASSET_PRIVATE &&
              static_cast<uint32_t>(acl::AccessScope::shared)==NAUTILUS_ASSET_SHARED);
struct SavedBuildingAccess {
    uint64_t building_id=0;
    acl::AccessPolicy access;
    uint32_t level=1;
};
// 排期与配方归 Production 管理，建筑归属和终态审计由场景保存。
struct FacilityJobRecord {
    gamekit::production::ProductionJob task;
    uint64_t building_id=0;
    bool collective_output=false;
    uint64_t closed_at_ms=0,recipient=0;
    uint32_t terminal=0;
};
struct SavedFacility {
    uint64_t building_id=0;
    std::vector<FacilityJobRecord> jobs;
    std::vector<StoredItem> items;
};
inline constexpr uint32_t max_surface_spawns=4096;
struct SpawnIdentity {
    EntityId id;
    EntityKind kind;
    std::string definition_id,faction;
    Pose pose,nest;
    double hp,stamina,rest;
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
    std::vector<FacilityJobRecord> production_history;
};
}
