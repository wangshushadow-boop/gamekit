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
#include "nautilus/systems/actor_lifecycle_system.hpp"
#include "nautilus/systems/session_persistence.hpp"
#include "nautilus/systems/environment_system.hpp"
#include "nautilus/core/session_events.hpp"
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

#include "nautilus/actor/actor_simulation.hpp"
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
    Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id=1,uint64_t planet_id=1,uint32_t style=NAUTILUS_FOREST,const PlanetGeneration& generation={});
    // 只由新宇宙初始化调用；旅行和读档使用已有玩家状态。
    void grant_starter_items();
    bool equip_starter_main_hand(){return player_assets_.equip_starter_main_hand(actors_.player().id);}
    void set_aim_ray(Vec3 camera,Vec3 direction){combat_state().aim_ray_=AimRay{camera,direction};}
    size_t arrow_count() const noexcept{return combat_executor_.arrow_count();}
    void read_arrows(std::span<nautilus_arrow> out) const{combat_executor_.read_arrows(out);}
    void apply_tuning(uint32_t domain,const char* yaml,bool validate_only);
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    void set_climate(ClimateTemplate climate){environment_system_.set_climate(std::move(climate));}
    nautilus_quickbar quickbar()const{return player_assets_.quickbar();}
    nautilus_instance_quickbar instance_quickbar()const{return player_assets_.instance_quickbar();}
    nautilus_error bind_quickslot_item(uint32_t slot,uint64_t item){return player_assets_.bind_quickslot_item(slot,item);}
    uint32_t gear_count()const noexcept{return static_cast<uint32_t>(inventory_system_.gear_count());}
    bool gear_info(uint32_t gear,nautilus_gear_info& out)const{return player_assets_.gear_info(gear,out);}
    bool weapon_geometry(uint32_t gear,nautilus_weapon_geometry& out)const;
    void read_equipped_gears(uint32_t* out)const noexcept{for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)out[i]=inventory_system_.worn(i);}
    nautilus_error bind_quickslot(uint32_t slot,uint32_t gear){return player_assets_.bind_quickslot(slot,gear);}
    nautilus_error swap_quickslots(uint32_t first,uint32_t second){return player_assets_.swap_quickslots(first,second);}
    nautilus_error equip_item(uint64_t item_id,int32_t target_slot=-1){return player_assets_.equip_item(player_actor(),item_id,target_slot);}
    nautilus_error unequip_slot(uint32_t slot,int32_t bag=-1,uint32_t cell=UINT32_MAX){return player_assets_.unequip_slot(player_actor(),slot,bag,cell);}
    nautilus_error move_item(uint64_t id,uint32_t bag,uint32_t cell){return inventory_system_.move_item(player_actor().id,id,bag,cell);}
    nautilus_error rename_bag(uint32_t bag,std::string_view name){return player_assets_.rename_bag(bag,name);}
    Game(const Game&)=delete;
    Game& operator=(const Game&)=delete;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    void set_motion(Vec3 movement,Vec3 facing,uint32_t action);
    uint32_t update(double elapsed_ms);
    void pause();
    void enable_planet_physics(); // 原生单机和服务端共用星球碰撞。
    void set_focus_actor(uint64_t id) noexcept{focus_actor_=id;}
    nautilus_lod_state lod_state() const noexcept{return npc_system_.lod_state(significance_);}
    void set_profiling(bool enabled) noexcept{profiler_.enabled(enabled);}
    nautilus_performance_state performance() const noexcept{return profiler_.frame();}
    void set_spatial_query(gamekit::spatial::SpatialQuery query) noexcept {spatial_system_.set_query(query);}
    void set_motion_provider(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept {
        spatial_system_.set_motion(surface,vertical,user);
    }
    GameSnapshot snapshot() const;
    const Config& movement_config() const noexcept{return config_;}
    ActorSimulationRules actor_simulation_rules()const noexcept{
        return {config_,weapon_system_,ability_system_,combat_executor_.geometry(),
            action_system_.policies(),action_system_.status_rules(),group_rules_};
    }
    uint64_t physics_scene_revision()const noexcept{return physics_scene_revision_;}
    double resource_radius(uint32_t kind)const{return spatial_system_.resource_radius(kind);}
    double building_radius(uint32_t kind)const{return spatial_system_.building_radius(kind);}
    nautilus_snapshot snapshot_header() const;
    size_t actor_count() const {return actors_.size();}
    void read_actors(std::span<nautilus_actor> out) const;
    uint32_t combat_actor_count()const noexcept;
    void read_hurt_bodies(std::span<nautilus_hurt_body> out)const noexcept;
    void read_combat_actors(std::span<nautilus_actor_combat_frame> out)const noexcept;
    const auto& bag_names() const {return inventory_system_.bag_names();}
    nautilus_player_attributes player_attributes()const{return player_assets_.player_attributes();}
    PlayerInventoryView player_inventory()const{return player_assets_.player_inventory();}
    const PlayerInventoryView& player_inventory_view()const{return player_assets_.player_inventory_view();}
    uint64_t inventory_revision() const noexcept{return inventory_system_.revision();}
    std::vector<nautilus_bush> bushes() const {return world_system_.bushes();}
    std::span<const nautilus_bush> bush_view() const noexcept{return world_system_.bushes();}
    uint32_t read_events(std::span<nautilus_event> out);
    uint32_t read_impacts(std::span<nautilus_impact> out);
    nautilus_attack_state attack_state() const noexcept{return action_system_.attack_state(player_actor());}
    void set_pose_sampler(nautilus_pose_sampler provider,void* user)noexcept{combat_executor_.set_pose_sampler(provider,user);}
    void validate_pose_sampler()const{combat_executor_.validate_pose_sampler();}
    nautilus_shop_state shop()const{return player_assets_.shop(world_system_.near_shop());}
    nautilus_home_state home_state()const{return world_system_.home_state(player_id_,planet_id_,environment_system_.frame().state.day_fraction);}
    std::span<const nautilus_building> buildings() const noexcept{return world_system_.buildings();}
    bool construction_tool_equipped()const;
    bool build_option(uint32_t kind,nautilus_build_option& out) const;
    bool home_process(uint32_t kind,nautilus_home_process& out) const;
    bool preview_building(uint32_t kind,double rotation,nautilus_building& out) const {
        return world_system_.preview_building(kind,rotation,out);
    }
    uint32_t craft_building(uint32_t kind){return world_system_.craft(player_actor(),kind);}
    uint32_t place_building(uint32_t kind,double rotation){return world_system_.place_building(player_actor(),kind,rotation);}
    uint32_t remove_building(uint64_t id){return world_system_.remove_building(player_actor(),id);}
    nautilus_error facility_action(uint64_t id,uint32_t op,uint64_t item,uint32_t count){
        return world_system_.facility_action(player_actor(),id,op,item,count);
    }
    nautilus_error facility_state(uint64_t id,nautilus_facility_state& out)const{return world_system_.facility_state(id,out);}
    nautilus_error warehouse_items(uint64_t id,std::vector<nautilus_player_item>& out)const{return world_system_.warehouse_items(id,out);}
    nautilus_planet_state planet_state()const{return world_system_.planet_state(environment_system_.frame().state.type);}
    std::span<const nautilus_terrain_sample> terrain() const{return planet_.samples();}
    std::span<const nautilus_scenery> scenery() const noexcept{return world_system_.scenery();}
    std::span<const nautilus_resource> resources() const{return world_system_.resources();}
    PlayerData capture_player()const{return persistence_.capture_player();}
    PlanetProgress capture_planet(uint64_t tick)const{return persistence_.capture_planet(tick);}
    bool restore_split(const PlayerData& player,const PlanetProgress& world){return persistence_.restore_split(player,world);}
    void set_time(uint64_t tick)noexcept{environment_system_.set_time(tick);}
    // 本地可信入口。加入返回本 Game 内的会话句柄，0 表示拒绝。
    uint64_t join_player(uint64_t player_id);
    uint64_t owner_player_id()const noexcept{return player_id_;}
    std::vector<PlayerData> capture_guests()const;
    bool restore_guest(const PlayerData& data);
    nautilus_error player_aim(uint64_t session,uint64_t seq,Vec3 camera,Vec3 direction);
    nautilus_error player_bind_slot(uint64_t session,uint64_t seq,uint32_t slot,uint64_t item);
    nautilus_error player_swap_slots(uint64_t session,uint64_t seq,uint32_t first,uint32_t second);
    bool leave_player(uint64_t session);
    uint64_t primary_session()const noexcept{return player_actor().session;}
    bool multiplayer()const noexcept{return members_.size()>1;}
    nautilus_error cancel_player_input(uint64_t session,uint64_t sequence);
    nautilus_error submit_player(uint64_t session,uint64_t sequence,Vec3 movement,Vec3 facing,
        uint32_t flags,uint32_t action,uint64_t target=0,bool update_continuous=true);
    nautilus_error switch_player_item(uint64_t session,uint64_t sequence,uint64_t item);
    nautilus_error equip_player_item(uint64_t session,uint64_t sequence,uint64_t item,int32_t slot);
    nautilus_error unequip_player_slot(uint64_t session,uint64_t sequence,uint32_t slot,int32_t bag,uint32_t cell);
    nautilus_error move_player_item(uint64_t session,uint64_t sequence,uint64_t item,uint32_t bag,uint32_t cell);
    nautilus_error player_facility(uint64_t session,uint64_t sequence,uint64_t building,uint32_t op,uint64_t item=0,uint32_t count=0);
    uint32_t player_build(uint64_t session,uint64_t sequence,uint32_t kind,double angle);
    uint32_t player_craft(uint64_t session,uint64_t sequence,uint32_t kind);
    uint32_t player_remove(uint64_t session,uint64_t sequence,uint64_t building);
    struct LocalMotion {
        ActorId id=0;Pose pose;Vec3 foot{};
        nautilus_motion_state state{};
        std::vector<double> dodge_curve;
        Vec3 movement{},facing{};
        double movement_scale=1.;
        uint32_t stance=NAUTILUS_WALK;
        bool aiming=false,charge_allowed=false,blocked=false;
    };
    struct LocalView{
        ActorId self;
        uint64_t tick;
        PlayerInventoryView inventory;
        std::vector<std::string> bag_names;
        nautilus_player_attributes attributes;
        uint64_t friendship;
        std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT> slots;
        std::array<uint32_t,NAUTILUS_QUICKSLOT_COUNT> slot_gears{};
        uint64_t pending;
        std::vector<nautilus_actor> visible;
        PlayerActionPreview action_preview;
        std::unordered_map<uint64_t,std::string> switch_clips;
        double movement_scale=1,surface_scale=1;
        LocalMotion motion{};
        std::string actor_simulation;
    };
    std::optional<LocalMotion> player_motion(uint64_t session) const;
    std::optional<LocalView> player_view(uint64_t session,bool include_actors=true)const;
    // 一个权威世界只采样一次，再按接收方裁剪。离线角色不进入网络空间索引。
    void network_actors(std::vector<nautilus_actor>& rows,std::vector<std::pair<ActorId,ActorId>>& targets,
                        std::vector<nautilus_motion_collider>* colliders=nullptr)const;
    void set_home_access(bool allowed) noexcept { world_system_.set_owner(allowed?player_id_:0); }
private:
    struct Member{size_t index;uint64_t wallet=0,sequence=0;};
    std::vector<Member> members_{{0}};
    // 会话只索引成员下标；角色重生换 ID 或数组扩容不影响查找。
    std::unordered_map<uint64_t,size_t> session_members_{{1,0}};
    std::vector<size_t> online_slots_;
    size_t physics_actor_capacity_=0;
    uint64_t physics_scene_revision_=0;
    uint64_t last_session_=1;
    uint64_t join_member(uint64_t id,const PlayerData* saved);
    ActorRuntime* accept(uint64_t session,uint64_t sequence);
    ActorRuntime& player_actor() noexcept{return actors_.player();}
    const ActorRuntime& player_actor() const noexcept{return actors_.player();}
    AbilityRuntime& combat_state() noexcept{return *player_actor().combat;}
    const AbilityRuntime& combat_state() const noexcept{return *player_actor().combat;}
    void say(uint32_t message){events_.publish(tick_,message);}
    ActionEffects action_effects() noexcept;
    void dispatch_world_command(const ActorCommand& command);
    CombatEffects combat_effects() noexcept;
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
    GroupRules group_rules_;
    AbilitySystem ability_system_;
    WeaponSystem weapon_system_;
    Planet planet_;
    gamekit::character::CharacterManager characters_;
    // 独立子系统拥有容器、装备与经济状态；Game 仅协调跨系统操作。
    InventorySystem inventory_system_{characters_,config_};
    EconomySystem economy_system_;
    CombatSystem combat_system_;
    NpcSystem npc_system_;
    ActorRegistry actors_;
    std::vector<double> step_speeds_; // 固定步暂存，初始化后复用
    ActionSystem action_system_;
    MovementSystem movement_system_{config_,spatial_system_,actors_,characters_,planet_};
    uint64_t tick_=0;
    uint64_t player_id_,planet_id_;
    SessionEvents events_;
    MessageSink messages_{this,[](void* u,uint32_t message){static_cast<Game*>(u)->say(message);}};
    PlayerAssetsSystem player_assets_{config_,actors_,characters_,inventory_system_,economy_system_,action_system_,weapon_system_,ability_system_,messages_};
    WorldSystem world_system_{config_,scheduler_,spatial_system_,planet_,actors_,player_assets_,messages_};
    EnvironmentSystem environment_system_;
    CombatExecutor combat_executor_{config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,
        spatial_system_,movement_system_,action_system_,combat_system_,planet_,world_system_.resources(),world_system_.scenery(),world_system_.buildings(),environment_system_.tick(),combat_effects()};
    ActorLifecycleSystem actor_lifecycle_{config_,planet_,actors_,characters_,inventory_system_,player_assets_,action_system_,combat_executor_,spatial_system_,world_system_};
    SessionPersistence persistence_{config_,actors_,characters_,inventory_system_,economy_system_,player_assets_,world_system_,player_id_,planet_id_,tick_};
    SimulationClock clock_;
};
}
