#pragma once
#include "nautilus/nautilus_api.h"
#include "nautilus/sphere.hpp"
#include "nautilus/planet.hpp"
#include "nautilus/weather.hpp"
#include "nautilus/universe_types.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/world/character_domain.hpp"
#include "nautilus/ecs/world/scene_runtime.hpp"
#include "nautilus/ecs/systems/ability_system.hpp"
#include "nautilus/ecs/systems/weapon_system.hpp"
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/ecs/world/actor_changes.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/ecs/components/state_controller.hpp"
#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/ecs/systems/significance_system.hpp"
#include "nautilus/core/profiler.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "nautilus/ecs/systems/movement_system.hpp"
#include "nautilus/ecs/systems/action_system.hpp"
#include "nautilus/surface/combat_executor.hpp"
#include "nautilus/ecs/systems/npc_system.hpp"
#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/ecs/systems/economy_system.hpp"
#include "nautilus/ecs/systems/actor_lifecycle_system.hpp"
#include "nautilus/ecs/systems/session_persistence.hpp"
#include "nautilus/ecs/systems/environment_system.hpp"
#include "nautilus/core/session_events.hpp"
#include "gamekit/character/character_manager.hpp"
#include "gamekit/composition/loadouts.hpp"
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
struct ConfigChange;
struct SurfaceSnapshot : nautilus_snapshot { std::vector<nautilus_actor> actors; };
// 地表玩法的具体运行时，不作为通用场景接口。
class SurfaceScene final : public SceneRuntime {
private:
    friend class SceneComposer;
    SurfaceScene(const std::filesystem::path& root,uint32_t seed,uint64_t planet_id,const PlanetType& type,const PlanetGeneration& generation,ItemIds ids,SceneEntities entities);
    friend class SceneManager;
    void publish_entities(){world_system_.entities().publish();}
public:
    bool set_aim_ray(Vec3 camera,Vec3 direction);
    size_t arrow_count() const noexcept{return combat_executor_.arrow_count();}
    void read_arrows(std::span<nautilus_arrow> out) const{combat_executor_.read_arrows(out);}
    nautilus_quickbar quickbar()const{return player_assets_.quickbar(player_actor());}
    nautilus_instance_quickbar instance_quickbar()const{return player_assets_.instance_quickbar(player_actor());}
    nautilus_error bind_quickslot_item(uint32_t slot,uint64_t item){return player_assets_.bind_quickslot_item(player_actor(),slot,item);}
    uint32_t gear_count()const noexcept{return static_cast<uint32_t>(inventory_system_.gear_count());}
    bool gear_info(uint32_t gear,nautilus_gear_info& out)const{return player_assets_.gear_info(gear,out);}
    bool weapon_geometry(uint32_t gear,nautilus_weapon_geometry& out)const;
    void read_equipped_gears(uint32_t* out)const noexcept{for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)out[i]=inventory_system_.worn_for(player_actor().id,i);}
    nautilus_error bind_quickslot(uint32_t slot,uint32_t gear){return player_assets_.bind_quickslot(player_actor(),slot,gear);}
    nautilus_error swap_quickslots(uint32_t first,uint32_t second){return player_assets_.swap_quickslots(player_actor(),first,second);}
    nautilus_error equip_item(uint64_t item_id,int32_t target_slot=-1){return player_assets_.equip_item(player_actor(),item_id,target_slot);}
    nautilus_error unequip_slot(uint32_t slot,int32_t bag=-1,uint32_t cell=UINT32_MAX){return player_assets_.unequip_slot(player_actor(),slot,bag,cell);}
    nautilus_error move_item(uint64_t id,uint32_t bag,uint32_t cell){return inventory_system_.move_item(player_actor().id,id,bag,cell);}
    nautilus_error rename_bag(uint32_t bag,std::string_view name){return inventory_system_.rename_bag(player_actor().id,bag,name);}
    SurfaceScene(const SurfaceScene&)=delete;
    SurfaceScene& operator=(const SurfaceScene&)=delete;
    nautilus_error submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id=0);
    void set_motion(Vec3 movement,Vec3 facing,uint32_t action);
    void set_focus_actor(uint64_t id) noexcept{focus_actor_=id;}
    nautilus_lod_state lod_state() const noexcept{return npc_system_.lod_state(significance_);}
    void set_profiling(bool enabled) noexcept{profiler_.enabled(enabled);}
    nautilus_performance_state performance() const noexcept{return profiler_.frame();}
    void set_spatial_query(gamekit::spatial::SpatialQuery query) noexcept {spatial_system_.set_query(query);}
    void set_motion_provider(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept {
        spatial_system_.set_motion(surface,vertical,user);
    }
    SurfaceSnapshot snapshot() const;
    const Config& movement_config() const noexcept{return config_;}
    uint64_t physics_scene_revision()const noexcept{return physics_scene_revision_;}
    double resource_radius(uint32_t kind)const{return spatial_system_.resource_radius(kind);}
    double building_radius(uint32_t kind)const{return spatial_system_.building_radius(kind);}
    nautilus_snapshot snapshot_header() const;
    size_t actor_count() const {return actors_.size();}
    void read_actors(std::span<nautilus_actor> out) const;
    uint32_t combat_actor_count()const noexcept;
    void read_hurt_bodies(std::span<nautilus_hurt_body> out)const noexcept;
    void read_combat_actors(std::span<nautilus_actor_combat_frame> out)const noexcept;
    const auto& bag_names() const {return inventory_system_.bag_names_for(player_actor().id);}
    nautilus_player_attributes player_attributes()const{return player_assets_.attributes_for(player_actor());}
    PlayerInventoryView player_inventory()const{return player_assets_.inventory_view_for(player_actor());}
    const PlayerInventoryView& player_inventory_view()const{return player_assets_.inventory_view_for(player_actor());}
    uint64_t inventory_revision() const noexcept{return inventory_system_.revision();}
    std::string item_display_name(std::string_view id)const{return inventory_system_.item_display_name(id);}
    std::vector<nautilus_bush> bushes() const {return world_system_.bushes();}
    std::span<const nautilus_bush> bush_view() const noexcept{return world_system_.bushes();}
    uint32_t read_events(std::span<nautilus_event> out);
    uint32_t read_impacts(std::span<nautilus_impact> out);
    nautilus_attack_state attack_state() const noexcept{return action_system_.attack_state(player_actor());}
    void set_pose_sampler(nautilus_pose_sampler provider,void* user)noexcept{combat_executor_.set_pose_sampler(provider,user);}
    void validate_pose_sampler()const{combat_executor_.validate_pose_sampler();}
    nautilus_shop_state shop()const{return economy_system_.shop(inventory_system_,player_actor().id,player_actor().wallet_id(),world_system_.near_shop(player_actor()));}
    uint64_t planet_id()const noexcept{return planet_id_;}
    uint64_t tick()const noexcept override{return tick_;}
    double radius()const noexcept{return config_.radius;}
    double day_fraction()const noexcept{return environment_system_.frame().state.day_fraction;}
    nautilus_home_state home_state()const{return world_system_.home_state(player_actor(),planet_id_,day_fraction());}
    std::span<const nautilus_building> buildings() const noexcept{return world_system_.buildings();}
    bool construction_tool_equipped()const;
    const auto& building_definitions()const noexcept{return config_.industry.construction.buildings;}
    const BuildingDefinition* building_definition(uint32_t kind)const noexcept{return config_.industry.construction.building(kind);}
    bool build_option(uint32_t kind,nautilus_build_option& out) const;
    bool home_process(uint32_t kind,nautilus_home_process& out) const;
    bool preview_building(uint32_t kind,double rotation,nautilus_building& out) const {
        return world_system_.preview_building(player_actor(),kind,rotation,out);
    }
    uint32_t craft_building(uint32_t kind){return world_system_.craft(player_actor(),kind);}
    uint32_t place_building(uint32_t kind,double rotation,uint32_t scope=NAUTILUS_ASSET_PUBLIC){return world_system_.place_building(player_actor(),kind,rotation,scope);}
    uint32_t remove_building(uint64_t id){return world_system_.remove_building(player_actor(),id);}
    nautilus_error facility_action(uint64_t id,uint32_t op,uint64_t item,uint32_t count){
        return world_system_.facility_action(player_actor(),id,op,item,count);
    }
    nautilus_error upgrade_building(uint64_t id,uint64_t revision){return world_system_.upgrade_building(player_actor(),id,revision);}
    nautilus_error production_jobs(uint64_t id,std::vector<nautilus_production_job>& out)const{return world_system_.production_jobs(player_actor(),id,out);}
    nautilus_error player_upgrade(uint64_t session,uint64_t seq,uint64_t id,uint64_t revision);
    nautilus_error player_production_jobs(uint64_t session,uint64_t id,std::vector<nautilus_production_job>& out)const;
    nautilus_error building_access(uint64_t id,nautilus_asset_access& out)const{return world_system_.building_access(player_actor(),id,out);}
    nautilus_error set_building_access(uint64_t id,uint32_t scope,uint64_t revision){return world_system_.set_building_access(player_actor(),id,scope,revision);}
    nautilus_error grant_building_access(uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){return world_system_.grant_building_access(player_actor(),id,member,rights,revision);}
    nautilus_error player_set_access(uint64_t session,uint64_t seq,uint64_t id,uint32_t scope,uint64_t revision);
    nautilus_error player_grant_access(uint64_t session,uint64_t seq,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision);
    nautilus_error player_building_access(uint64_t session,uint64_t id,nautilus_asset_access& out,BuildingActions& actions)const;
    nautilus_error player_facility_state(uint64_t session,uint64_t id,nautilus_facility_state& out)const;
    nautilus_error player_warehouse_items(uint64_t session,uint64_t id,std::vector<nautilus_player_item>& out)const;
    nautilus_error facility_state(uint64_t id,nautilus_facility_state& out)const{return world_system_.facility_state(player_actor(),id,out);}
    nautilus_error warehouse_items(uint64_t id,std::vector<nautilus_player_item>& out)const{return world_system_.warehouse_items(player_actor(),id,out);}
    nautilus_planet_state planet_state()const{return world_system_.planet_state(environment_system_.frame().state.type,local_session_?player_actor().collection_mask():0);}
    std::span<const nautilus_terrain_sample> terrain() const{return planet_.samples();}
    std::span<const nautilus_scenery> scenery() const noexcept{return world_system_.scenery();}
    std::span<const nautilus_resource> resources() const{return world_system_.resources();}
    auto take_surveys(){return world_system_.take_surveys();}
    PlanetProgress capture_planet(uint64_t tick)const{
        auto out=persistence_.capture_planet(tick);
        actor_lifecycle_.capture(out);return out;
    }
    void set_time(uint64_t tick)noexcept{environment_system_.set_time(tick);}
    const nautilus_weather_state& weather()const noexcept{return environment_system_.frame().state;}
    std::optional<uint64_t> next_weather(uint64_t tick,uint32_t type)const;
    EntityId spawn_actor(uint64_t session,const std::string& definition);
    using NpcOrder=business::civilization::npc::Order;
    bool issue_npc_order(const NpcOrder& order);
    bool recall_npc_order(const NpcOrder& order);
    std::vector<NpcOrder> npc_orders()const;
    std::vector<EntityId> npc_entities(const NpcOrder& order)const;
    bool remove_actor(EntityId entity);
    uint32_t create_building(uint64_t session,uint32_t kind,double rotation);
    bool update_production(uint64_t session,uint64_t building,bool start);
    // 成功与拒绝分别保留，短时间内交错到达也不会把拒绝误报为成功。
    struct AimReceipt {uint64_t accepted=0,rejected=0;int32_t error=NAUTILUS_OK;};
    AimReceipt aim_receipt(uint64_t session)const{return controllers_.at(session).aim;}
    uint64_t movement_ack(uint64_t session)const override{return controllers_.at(session).motion_ack;}
    uint64_t controlled_character(uint64_t session)const;
    uint64_t controlling_player(uint64_t session)const;
    bool has_players()const noexcept{return !controllers_.empty();}
    nautilus_error player_aim(uint64_t session,uint64_t seq,Vec3 camera,Vec3 direction);
    nautilus_error player_bind_slot(uint64_t session,uint64_t seq,uint32_t slot,uint64_t item);
    nautilus_error player_swap_slots(uint64_t session,uint64_t seq,uint32_t first,uint32_t second);
    uint64_t primary_session()const noexcept{return local_session_;}
    bool multiplayer()const noexcept{return controllers_.size()>1;}
    nautilus_error cancel_player_input(uint64_t session,uint64_t sequence,bool update_continuous=true);
    nautilus_error submit_player(uint64_t session,uint64_t sequence,Vec3 movement,Vec3 facing,
        uint32_t flags,uint32_t action,uint64_t target=0,bool update_continuous=true);
    nautilus_error switch_player_item(uint64_t session,uint64_t sequence,uint64_t item);
    nautilus_error equip_player_item(uint64_t session,uint64_t sequence,uint64_t item,int32_t slot);
    nautilus_error unequip_player_slot(uint64_t session,uint64_t sequence,uint32_t slot,int32_t bag,uint32_t cell);
    nautilus_error move_player_item(uint64_t session,uint64_t sequence,uint64_t item,uint32_t bag,uint32_t cell);
    nautilus_error player_facility(uint64_t session,uint64_t sequence,uint64_t building,uint32_t op,uint64_t item=0,uint32_t count=0);
    nautilus_error player_world_action(uint64_t session,uint64_t sequence,uint32_t action);
    uint32_t player_build(uint64_t session,uint64_t sequence,uint32_t kind,double angle,uint32_t scope=NAUTILUS_ASSET_PUBLIC);
    uint32_t player_craft(uint64_t session,uint64_t sequence,uint32_t kind);
    uint32_t player_remove(uint64_t session,uint64_t sequence,uint64_t building);
    struct LocalMotion {
        ActorId id=0;Pose pose;Vec3 foot{};
        nautilus_motion_state state{};
        Vec3 movement{};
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
        double movement_scale=1,surface_scale=1;
        std::string actor_simulation;
        std::vector<nautilus_action_result> action_results; // 最近权威固定步的只读准入/提交反馈
    };
    bool can_attack_actor(ActorId source,ActorId target)const{return action_system_.can_attack(source,target);}
    std::optional<LocalMotion> player_motion(uint64_t session) const;
    std::span<const nautilus_action_result> action_results(uint64_t session) const;
    std::optional<LocalView> player_view(uint64_t session,bool include_actors=true)const;
    // 一个权威世界只采样一次，再按接收方裁剪。离线角色不进入网络空间索引。
    void network_actors(std::vector<nautilus_actor>& rows,std::vector<std::pair<ActorId,ActorId>>& targets,
                        std::vector<nautilus_motion_collider>* colliders=nullptr)const;
private:
    friend class GameHost; // 仅本地输入暂停，关系操作统一通过 SceneRuntime 的私有协议。
    void advance(const SceneFrame& frame)override;
    void pause();
    void apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only);
    void enable_planet_physics(); // 地表装配器选择本机 Jolt；容量扩张仍由地表实现维护。
    void set_climate(ClimateTemplate climate){environment_system_.set_climate(std::move(climate));}
    bool restore_planet(const PlanetProgress& world){return !has_residents()&&persistence_.restore_planet(world);}
    InstanceData active_data()const override{return SurfaceInstanceData{generation_,{}};}
    InstanceData capture_data(uint64_t tick)const override{return SurfaceInstanceData{generation_,capture_planet(tick)};}
    bool mount_character(uint64_t character,const std::optional<ScenePlacement>& placement,ControllerKind kind)override;
    bool unmount_character(uint64_t character)noexcept override;
    uint64_t take_control(uint64_t character,uint64_t player)override;
    bool release_control(uint64_t session,ControllerKind next)override;
    bool set_controller(uint64_t character,ControllerKind kind)override;
    void bind_local(uint64_t session)override;
    void set_organizations(OrganizationView snapshot)override{
        world_system_.set_organizations(std::move(snapshot));
    }
    ScenePlacement character_placement(uint64_t character)const override;
    bool relocate_character(uint64_t character,Vec3 position)override;
    bool retire_actor(ActorRuntime& actor)noexcept;
    void retire_spawn(EntityId id);
    ControllerKind character_controller(uint64_t character)const override;
    bool has_residents()const noexcept override;
    int32_t execute(const SceneMessage& message)override;
    struct ControlSession {uint64_t character=0,sequence=0,motion_ack=0;AimReceipt aim{};};
    std::map<uint64_t,ControlSession> controllers_;
    // 绑定使用持久角色 ID；不依赖角色数组位置。
    ActorRuntime* resident_actor(uint64_t id)noexcept;
    const ActorRuntime* resident_actor(uint64_t id)const noexcept;
    bool insert_resident(CharacterState& state,const std::optional<SurfacePose>& placement,ControllerKind kind);
    const ActorRuntime* controlled_actor(uint64_t session)const noexcept;
    std::vector<size_t> online_slots_;
    friend class WorldServices;
    struct Ground {
        std::vector<nautilus_terrain_sample> samples;
        MovementSystem::PlayerMotion motion;
    };
    MovementSystem::PlayerMotion ground_motion(std::span<const nautilus_terrain_sample>,size_t capacity);
    Ground prepare_ground(std::vector<nautilus_terrain_sample> samples);
    void publish_ground(Ground&& ground)noexcept;
    size_t physics_actor_capacity_=0;
    uint64_t physics_scene_revision_=0;
    uint64_t last_session_=0,local_session_=0; // 本地表现选择，不参与权威身份与玩法判定
    ActorRuntime* accept(uint64_t session,uint64_t sequence);
    ActorRuntime& player_actor() noexcept{return *resident_actor(controllers_.at(local_session_).character);}
    const ActorRuntime& player_actor() const noexcept{return *resident_actor(controllers_.at(local_session_).character);}
    void say(uint32_t message){events_.publish(tick_,message);}
    ActionEffects action_effects() noexcept;
    void dispatch_world_command(const ActorCommand& command);
    CombatEffects combat_effects() noexcept;
    void prepare(ActorId source,ActorId target);
    NpcEffects npc_effects() noexcept;
    void step();
    // 固定步顺序不变；移动、攻击与收尾独立组织。
    NpcStep npc_step();
    void collect_lightweight_intents(double dt);
    PlanetGeneration generation_;
    Config& config_=domain_.profile_;
    SignificanceSystem significance_;
    uint64_t focus_actor_=0;
    mutable Profiler profiler_;
    SpatialSystem spatial_system_{config_,scheduler_,profiler_,cells_};
    GroupRules group_rules_;
    AbilitySystem ability_system_;
    WeaponSystem weapon_system_;
    Planet planet_;
    // 引用仅指向本场景生命周期内的独占角色域。
    gamekit::character::CharacterManager& characters_=domain_.characters_;
    InventorySystem& inventory_system_=domain_.inventory_;
    EconomySystem& economy_system_=domain_.economy_;
    CombatSystem combat_system_;
    NpcSystem npc_system_;
    ActorWorld actors_;
    ActorRespawns respawns_{actors_};
    ActorSimulation actor_simulation_;
    ActionSystem action_system_;
    MovementSystem movement_system_{config_,spatial_system_,actors_,characters_,planet_};
    uint64_t tick_=0;
    uint64_t planet_id_;
    SessionEvents events_;
    MessageSink messages_{this,[](void* u,uint32_t message){static_cast<SurfaceScene*>(u)->say(message);}};
    PlayerAssetsSystem player_assets_{config_,actors_,characters_,inventory_system_,economy_system_,action_system_,weapon_system_,ability_system_,messages_};
    WorldSystem world_system_;
    EnvironmentSystem environment_system_;
    SurfaceCombatExecutor combat_executor_{config_,actors_,characters_,inventory_system_,weapon_system_,ability_system_,
        spatial_system_,movement_system_,action_system_,combat_system_,planet_,world_system_.resources(),world_system_.scenery(),world_system_.buildings(),tick_,combat_effects(),world_system_.entities()};
    ActorLifecycleSystem actor_lifecycle_{config_,planet_,actors_,characters_,inventory_system_,combat_executor_,spatial_system_,world_system_,&domain_};
    SessionPersistence persistence_{inventory_system_,economy_system_,world_system_,tick_};
};
}
