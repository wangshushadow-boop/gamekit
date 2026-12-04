#pragma once
#include "nautilus_api.h"
#include "sphere.hpp"
#include "planet.hpp"
#include "weather.hpp"
#include "universe_types.hpp"
#include "nautilus_config.hpp"
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/systems/weapon_system.hpp"
#include "nautilus/actor/actor_registry.hpp"
#include "nautilus/actor/state_controller.hpp"
#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/core/budget_manager.hpp"
#include "nautilus/systems/significance_system.hpp"
#include "nautilus/core/profiler.hpp"
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/systems/npc_system.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/systems/economy_system.hpp"
#include "gamekit/character/character_manager.hpp"
#include "gamekit/action/action_controller.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/combat/combat_calculator.hpp"
#include "gamekit/ai/ai_calculator.hpp"
#include "gamekit/spatial/spatial_query.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <array>
#include <deque>
#include <filesystem>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nautilus {
class SimulationClock {
public:
    uint32_t accumulate(double elapsed_ms) noexcept;
    void reset() noexcept {accumulator_=0;dropped_=0;}
    double backlog()const noexcept{return accumulator_;}
    double dropped()const noexcept{return dropped_;}
private:
    double accumulator_=0,dropped_=0;
};
struct GameSnapshot : nautilus_snapshot { std::vector<nautilus_actor> actors; };
class Game {
public:
    Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id=1,uint64_t planet_id=1,uint32_t style=NAUTILUS_FOREST);
    // 只由新宇宙初始化调用；旅行和读档使用已有玩家状态。
    void grant_starter_items();
    void set_bow_sight(Vec3 camera,Vec3 direction,Vec3 grip){combat_state().bow_sight_=BowSight{camera,direction,grip};}
    size_t arrow_count() const noexcept{return combat_executor_.arrow_count();}
    void read_arrows(std::span<nautilus_arrow> out) const{combat_executor_.read_arrows(out);}
    void apply_tuning(bool attacks,const char* yaml,bool validate_only);
    nautilus_quickbar quickbar() const;
    nautilus_instance_quickbar instance_quickbar() const;
    nautilus_error bind_quickslot_item(uint32_t slot,uint64_t item);
    uint32_t gear_count()const noexcept{return static_cast<uint32_t>(inventory_system_.gear_count());}
    bool gear_info(uint32_t gear,nautilus_gear_info& out) const;
    void read_equipped_gears(uint32_t* out)const noexcept{for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)out[i]=inventory_system_.worn(i);}
    nautilus_error bind_quickslot(uint32_t slot,uint32_t gear);
    nautilus_error swap_quickslots(uint32_t first,uint32_t second);
    nautilus_error equip_item(uint64_t item_id,int32_t target_slot=-1);
    nautilus_error unequip_slot(uint32_t slot,int32_t bag=-1,uint32_t cell=UINT32_MAX);
    nautilus_error move_item(uint64_t id,uint32_t bag,uint32_t cell);
    nautilus_error rename_bag(uint32_t bag,std::string_view name);
    Game(const Game&)=delete;
    Game& operator=(const Game&)=delete;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    void set_motion(Vec3 movement,Vec3 facing,uint32_t action);
    uint32_t update(double elapsed_ms);
    void pause();
    void set_focus_actor(uint64_t id) noexcept{focus_actor_=id;}
    nautilus_lod_state lod_state() const noexcept{return npc_system_.lod_state(significance_);}
    void set_profiling(bool enabled) noexcept{profiler_.enabled(enabled);}
    nautilus_performance_state performance() const noexcept{return profiler_.frame();}
    void set_spatial_query(gamekit::spatial::SpatialQuery query) noexcept {spatial_system_.set_query(query);}
    void set_motion_provider(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept {
        spatial_system_.set_motion(surface,vertical,user);
    }
    GameSnapshot snapshot() const;
    nautilus_snapshot snapshot_header() const;
    size_t actor_count() const {return actors_.size();}
    void read_actors(std::span<nautilus_actor> out) const;
    uint32_t combat_actor_count()const noexcept;
    void read_hurt_bodies(std::span<nautilus_hurt_body> out)const noexcept;
    void read_combat_actors(std::span<nautilus_actor_combat_frame> out)const noexcept;
    const auto& bag_names() const {return inventory_system_.bag_names();}
    nautilus_player_attributes player_attributes() const;
    PlayerInventoryView player_inventory() const;
    const PlayerInventoryView& player_inventory_view() const;
    uint64_t inventory_revision() const noexcept{return inventory_system_.revision();}
    std::vector<nautilus_bush> bushes() const {return bushes_;}
    std::span<const nautilus_bush> bush_view() const noexcept{return bushes_;}
    uint32_t read_events(std::span<nautilus_event> out);
    uint32_t read_impacts(std::span<nautilus_impact> out);
    nautilus_attack_state attack_state() const noexcept{return action_system_.attack_state();}
    void set_pose_sampler(nautilus_pose_sampler provider,void* user)noexcept{combat_executor_.set_pose_sampler(provider,user);}
    void validate_pose_sampler()const{combat_executor_.validate_pose_sampler();}
    void set_weapon_sweep(nautilus_weapon_sweep provider,void* user) noexcept {combat_executor_.set_weapon_sweep(provider,user);}
    void set_shield_query(nautilus_shield_query provider,void* user) noexcept {combat_executor_.set_shield_query(provider,user);}
    nautilus_shop_state shop() const;
    nautilus_home_state home_state() const;
    std::span<const nautilus_building> buildings() const noexcept{return buildings_;}
    nautilus_planet_state planet_state() const;
    std::span<const nautilus_terrain_sample> terrain() const{return planet_.samples();}
    std::span<const nautilus_scenery> scenery() const noexcept{return scenery_;}
    std::span<const nautilus_resource> resources() const{return resources_;}
    PlayerData capture_player() const;
    PlanetProgress capture_planet(uint64_t tick) const;
    bool restore_split(const PlayerData&,const PlanetProgress&);
    void set_time(uint64_t tick) noexcept;
    void deny_action(){say(NAUTILUS_OWNERSHIP_REQUIRED);}
private:
    ActorRuntime& player_actor() noexcept{return actors_.player();}
    const ActorRuntime& player_actor() const noexcept{return actors_.player();}
    PlayerState& player_state() noexcept{return *player_actor().control;}
    const PlayerState& player_state() const noexcept{return *player_actor().control;}
    CombatState& combat_state() noexcept{return *player_actor().combat;}
    const CombatState& combat_state() const noexcept{return *player_actor().combat;}
    uint64_t create_actor(uint32_t kind,std::string_view faction={});
    void respawn(size_t actor);
    uint32_t berries() const;
    bool add_berry(uint32_t quantity=1);
    bool take_berry();
    uint32_t player_item_count(std::string_view item) const;
    bool take_item(std::string_view item);
    gamekit::inventory::InventoryError add_player(std::string_view item,uint32_t quantity);
    void trade(uint32_t action);
    bool restore_inventory_and_wallets(const PlayerData&,const PlanetProgress&);
    bool restore_buildings(const PlanetProgress&);
    void equip_tool(bool steel=true);
    bool equip_definition(uint32_t gear);
    uint32_t equipment_mask() const noexcept;
    bool restore_bags(const PlayerData& player);
    // 全身时间线负责动作互斥，行走仍独立推进。待切换装备只保留最后一次选择。
    static constexpr uint32_t switch_action=NAUTILUS_QUICKSLOT_1;
    std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> quickslots_{};
    void select_quickslot(uint32_t index);
    void update_weapon_switch(double dt);
    bool switching() const noexcept {return player_actor().state.equipment().timeline.id()==switch_action;}
    nautilus_error equip_bag_item(uint64_t item_id,int32_t target_slot);
    void spawn_wildlife();
    void spawn_combatants(const std::filesystem::path& root);
    void init_home();
    void update_home(double dt);
    void update_ecology();
    void init_resources();
    bool water_at(Vec3 p) const;
    uint32_t weather() const noexcept;
    void gather(uint32_t kind);
    void craft(uint32_t kind);
    void place_building(uint32_t kind);
    void remove_building();
    bool can_place(Vec3 p,uint32_t kind) const;
    void init_scenery();
    double building_radius(uint32_t kind) const noexcept{return spatial_system_.building_radius(kind);}
    double resource_radius(uint32_t kind) const noexcept{return spatial_system_.resource_radius(kind);}
    void refresh_obstacles(){spatial_system_.refresh_obstacles(scenery_,resources_,buildings_);}
    void rebuild_spatial();
    void invalidate_obstacles() noexcept{spatial_system_.invalidate_obstacles();}
    void advance_cooldowns(double dt);
    void say(uint32_t message);
    double distance(Vec3 a,Vec3 b) const {return spatial_system_.distance(a,b);}
    void interact();
    void plant();
    ActionEffects action_effects() noexcept;
    void dispatch_world_command(const ActorCommand& command);
    CombatEffects combat_effects() noexcept;
    bool can_gather_resource(const nautilus_resource& resource) const;
    void collect_resource(nautilus_resource& resource);
    void prepare(ActorId source,ActorId target);
    NpcEffects npc_effects() noexcept;
    void step(double dt);
    // 固定步顺序不变；移动、攻击与收尾独立组织。
    NpcStep npc_step();
    void update_npcs(double dt);
    Config config_;
    SystemScheduler scheduler_;
    SignificanceSystem significance_;
    uint64_t focus_actor_=0;
    mutable Profiler profiler_;
    SpatialSystem spatial_system_{config_,scheduler_,profiler_};
    // 只推进活跃冷却，保留逐固定步精度和存档中剩余秒数。
    std::vector<size_t> active_bushes_,active_resources_;
    GroupRules group_rules_;
    AbilitySystem ability_system_;
    WeaponSystem weapon_system_;
    Planet planet_;
    gamekit::character::CharacterManager characters_;
    // 独立子系统拥有容器、装备与经济状态；Game 仅协调跨系统操作。
    InventorySystem inventory_system_{characters_,config_};
    // 仅只读快照缓存，版本/金钱/实例 ID 任一变化都重新构造。
    mutable PlayerInventoryView inventory_view_cache_;
    mutable uint64_t inventory_cache_revision_=0,inventory_cache_gold_=0,inventory_cache_actor_=0;
    EconomySystem economy_system_;
    CombatSystem combat_system_;
    NpcSystem npc_system_;
    ActorRegistry actors_;
    std::vector<double> step_speeds_; // 固定步暂存，初始化后复用
    ActionSystem action_system_;
    MovementSystem movement_system_{config_,spatial_system_,actors_,characters_,planet_};
    uint64_t tick_=0,friendship_=0;
    std::vector<nautilus_bush> bushes_;
    Vec3 rock_,home_;
    uint64_t player_id_,planet_id_,next_building_id_=1;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    ClimateTemplate climate_;
    WeatherSchedule weather_schedule_;
    WeatherFrame environment_{};
    uint64_t universe_tick_=0;
    uint32_t collection_mask_=0;
    std::vector<nautilus_building> buildings_;
    uint32_t message_=NAUTILUS_WELCOME;
    CombatExecutor combat_executor_{config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,
        spatial_system_,movement_system_,action_system_,combat_system_,planet_,resources_,scenery_,buildings_,universe_tick_,combat_effects()};
    std::deque<nautilus_event> events_;
    SimulationClock clock_;
};
}
