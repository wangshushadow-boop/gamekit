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
#include "nautilus/spatial/spatial_hash.hpp"
#include "nautilus/systems/combat_system.hpp"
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
    size_t arrow_count() const noexcept{return arrows_.size();}
    void read_arrows(std::span<nautilus_arrow> out) const;
    void apply_tuning(bool attacks,const char* yaml,bool validate_only);
    nautilus_quickbar quickbar() const;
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
    nautilus_lod_state lod_state() const noexcept;
    void set_profiling(bool enabled) noexcept{profiler_.enabled(enabled);}
    nautilus_performance_state performance() const noexcept{return profiler_.frame();}
    void set_spatial_query(gamekit::spatial::SpatialQuery query) noexcept {spatial_query_=query;}
    void set_motion_provider(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept {
        surface_motion_=surface;vertical_motion_=vertical;motion_user_=user;
    }
    GameSnapshot snapshot() const;
    nautilus_snapshot snapshot_header() const;
    size_t actor_count() const {return actors_.size();}
    void read_actors(std::span<nautilus_actor> out) const;
    const auto& bag_names() const {return inventory_system_.bag_names();}
    nautilus_player_attributes player_attributes() const;
    PlayerInventoryView player_inventory() const;
    const PlayerInventoryView& player_inventory_view() const;
    uint64_t inventory_revision() const noexcept{return inventory_system_.revision();}
    std::vector<nautilus_bush> bushes() const {return bushes_;}
    std::span<const nautilus_bush> bush_view() const noexcept{return bushes_;}
    uint32_t read_events(std::span<nautilus_event> out);
    uint32_t read_impacts(std::span<nautilus_impact> out);
    nautilus_attack_state attack_state() const noexcept;
    void set_weapon_sweep(nautilus_weapon_sweep provider,void* user) noexcept {weapon_sweep_=provider;sweep_user_=user;}
    void set_shield_query(nautilus_shield_query provider,void* user) noexcept {shield_query_=provider;shield_user_=user;}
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
    std::optional<size_t> melee_target_index() const noexcept{
        const auto id=combat_state().melee_target_;
        return id?actors_.index_of(*id):std::nullopt;
    }
    double preparation_hold() const noexcept{
        const auto& state=combat_state();
        return state.attack_release_pending_?state.attack_released_hold_s_:state.attack_hold_s_;
    }
    uint64_t create_actor(uint32_t kind);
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
    uint32_t owned_gear_mask() const;
    bool restore_bags(const PlayerData& player);
    // 全身时间线负责动作互斥，行走仍独立推进。待切换装备只保留最后一次选择。
    static constexpr uint32_t switch_action=NAUTILUS_QUICKSLOT_1;
    std::array<uint32_t,NAUTILUS_QUICKSLOT_COUNT> quickslots_{};
    uint32_t desired_gear_=0;
    void select_quickslot(uint32_t index);
    void start_weapon_switch_if_ready();
    void update_weapon_switch(double dt);
    bool switching() const noexcept {return player_actor().state.equipment().timeline.id()==switch_action;}
    nautilus_error equip_bag_item(uint64_t item_id,int32_t target_slot);
    void spawn_wildlife();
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
    double building_radius(uint32_t kind) const noexcept;
    double resource_radius(uint32_t kind) const noexcept;
    void refresh_obstacles();
    void rebuild_spatial();
    void update_actor_spatial(const ActorRuntime& actor) noexcept;
    std::vector<size_t> nearby(const SpatialHash& index,Vec3 p,double range,size_t count) const;
    std::span<const double> local_obstacles(Vec3 from,Vec3 to,double padding,std::vector<double>& scratch) const noexcept;
    void invalidate_obstacles() noexcept{obstacles_dirty_=true;}
    void advance_cooldowns(double dt);
    bool visible(Vec3 from,Vec3 to) const noexcept;
    bool can_approach(Vec3 from,Vec3 goal) const noexcept;
    bool move_pose(Pose& pose,double distance_m,bool avoid,bool slide=false) const noexcept;
    bool execute_actor_motion(ActorRuntime& actor,const ActorCommand& command,double distance_m,bool avoid,bool slide=false) noexcept;
    void say(uint32_t message);
    double distance(Vec3 a,Vec3 b) const {return angular(a,b)*config_.radius;}
    void interact();
    void plant();
    void primary_action(uint64_t locked_id,bool heavy=false);
    bool start_attack(const AttackDefinition&,uint64_t locked_id,uint32_t combo_step,bool prepared=false,double prefix=0.);
    bool preparing_attack() const noexcept;
    void attack_press(uint64_t locked_id);
    void attack_release();
    bool begin_attack_prepare(uint64_t locked_id,bool chain=false);
    void update_attack_prepare(double dt,bool approaching);
    double preparation_fraction() const noexcept;
    void clear_attack_input() noexcept;
    void begin_combat_debug() noexcept;
    const AttackDefinition* next_attack(const AttackDefinition& action) const noexcept{return ability_system_.next(action);}
    double projectile_draw(uint32_t gear) const noexcept{return weapon_system_.draw_time(gear,config_);}
    bool has_projectile(uint32_t gear) const noexcept{return weapon_system_.projectile(gear,ability_system_);}
    bool owns_action(uint32_t gear,const AttackDefinition& action) const noexcept{return weapon_system_.profile(gear).moveset_index==action.moveset_index;}
    const InnateAbility* innate_ability(uint32_t kind) const noexcept{return ability_system_.resolve(kind,0,false).innate;}
    const AttackDefinition* entry_attack(uint32_t gear,bool heavy) const noexcept;
    bool can_cancel_attack(uint32_t action) const noexcept;
    uint32_t attack_cancel_mask() const noexcept;
    void process_action_requests(double dt);
    gamekit::action::Tags action_tags() const noexcept;
    gamekit::action::Tags actor_tags(const ActorRuntime& actor) const noexcept;
    ActionRule attack_rule(const AttackDefinition& definition,bool preparing=false) const noexcept;
    void apply_guard_stun(double duration);
    void clear_actor_actions(ActorRuntime& actor);
    double attack_remaining() const noexcept;
    double dodge_elapsed() const noexcept;
    bool buffered_attack() const noexcept;
    bool buffered_dodge() const noexcept;
    void clear_attack_buffer() noexcept;
    void cancel_attack() noexcept;
    void consume_buffered_attack();
    bool spend_stamina(double amount);
    uint32_t player_action_mode() const noexcept;
    void select_melee_target(uint64_t locked_id);
    bool can_gather_resource(const nautilus_resource& resource) const;
    void collect_resource(nautilus_resource& resource);
    void jump();
    void press_jump();
    bool dodge(uint32_t kind,std::optional<Vec3> direction={});
    double dodge_duration() const noexcept;
    double dodge_invulnerability() const noexcept;
    double dodge_progress(double elapsed) const noexcept;
    struct Arrow {
        nautilus_arrow flight;
        double speed,remaining,damage_scale,impact_scale;
        float attack;
        uint64_t attack_serial;
        uint32_t gear=0; // 发射时的装备编号，换装后仍保持原投射物语义
        double embedded_s=0;
    };
    std::vector<Arrow> arrows_;
    uint64_t next_arrow_id_=1;
    void loose_arrow(double charge);
    void advance_arrows(double dt);
    struct ArrowContact { double distance; size_t actor; bool hit; };
    ArrowContact trace_arrow(Vec3 origin,Vec3 direction,double length) const;
    bool hit(size_t from,size_t to,const Vec3* contact=nullptr,const Arrow* arrow=nullptr);
    void prepare(size_t beast,size_t target);
    void execute_npc_attack(const ActorCommand& command);
    void strike();
    void sweep_attack(double previous_s,double elapsed_s);
    double attack_range() const noexcept;
    void step(double dt);
    // 固定步顺序不变；移动、攻击与收尾独立组织。
    double update_player_movement(double dt);
    void update_player_attack(double dt,double speed);
    void finish_player_attack();
    void update_animal(size_t index,double dt);
    void update_npcs(double dt);
    bool npc_due(const ActorRuntime& actor,bool perception) const noexcept;
    bool update_beast_pursuit(size_t index,double dt);
    Config config_;
    SystemScheduler scheduler_;
    SignificanceSystem significance_;
    BudgetManager ai_budget_;
    uint64_t focus_actor_=0,far_updates_=0,far_deferred_=0;
    std::array<uint32_t,3> lod_counts_{};
    mutable Profiler profiler_;
    SpatialHash actor_index_,bush_index_,resource_index_,obstacle_index_;
    bool obstacles_dirty_=true,actor_index_valid_=true;
    double max_obstacle_radius_=0;
    // 只推进活跃冷却，保留逐固定步精度和存档中剩余秒数。
    std::vector<size_t> active_bushes_,active_resources_;
    ActionPolicies action_policies_;
    GroupRules group_rules_;
    StatusRules status_rules_;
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
    uint64_t tick_=0,friendship_=0;
    std::vector<nautilus_bush> bushes_;
    Vec3 rock_,home_;
    uint64_t player_id_,planet_id_,next_building_id_=1;
    std::vector<nautilus_resource> resources_;
    std::vector<nautilus_scenery> scenery_;
    gamekit::spatial::SpatialQuery spatial_query_{};
    gamekit_surface_motion surface_motion_=nullptr;
    gamekit_vertical_motion vertical_motion_=nullptr;
    void* motion_user_=nullptr;
    std::vector<double> obstacles_; // 当前固定步的 xyz + 足迹半径
    ClimateTemplate climate_;
    WeatherSchedule weather_schedule_;
    WeatherFrame environment_{};
    uint64_t universe_tick_=0;
    uint32_t collection_mask_=0;
    std::vector<nautilus_building> buildings_;
    uint32_t message_=NAUTILUS_WELCOME;
    // 引擎查询回调属于活动场景，而非角色实例。
    nautilus_weapon_sweep weapon_sweep_=nullptr;
    void* sweep_user_=nullptr;
    nautilus_shield_query shield_query_=nullptr;
    void* shield_user_=nullptr;
    std::vector<nautilus_sweep_candidate> sweep_candidates_;
    std::vector<nautilus_sweep_contact> sweep_contacts_;
    std::deque<nautilus_event> events_;
    SimulationClock clock_;
};
}
