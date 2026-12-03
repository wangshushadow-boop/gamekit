#pragma once
#include "nautilus_api.h"
#include "sphere.hpp"
#include "planet.hpp"
#include "weather.hpp"
#include "universe_types.hpp"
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
struct Config {
    uint32_t schema_version=1;
    double radius,sprint_speed,crouch_speed,jump_speed,gravity,charge_height,guard_damage_factor,turn_speed,
        reach,regrow,rest,melee_assist_range_m,windup,charge_speed;
    double beast_alert_range_m,beast_charge_start_m,beast_leash_m,beast_chase_speed_mps;
    double weapon_switch_s;
    uint32_t bag_slots;
    uint64_t bag_weight_g;
    uint64_t player_gold,merchant_gold;
    uint32_t merchant_berries,merchant_seeds,merchant_slots;
    uint64_t merchant_weight_g;
    double shop_reach;
    double resource_regrow_s;
    uint32_t bench_wood,cabin_wood,cabin_stone;
    double player_radius_m,tree_radius_m,rock_radius_m,house_radius_m,bench_radius_m,cabin_radius_m,table_radius_m,chair_radius_m,ship_radius_m;
    uint32_t starter_berries,starter_seeds,starter_wood,starter_stone,starter_benches,starter_cabins,starter_steel_tool,wild_rabbits,wild_beasts,starter_gear,bag_count;
    double dodge_duration_s,dodge_distance_m;
    std::vector<double> dodge_curve{};
    // P1 战斗时序及受击业务参数，单位与 world.yaml 对应。
    double hit_stun_s=0,hit_stun_cooldown_s=0,knockback_m=0,knockback_s=0;
    // 独立武器业务参数：距离、时间、伤害倍率、硬直/击退倍率。
    double sword_range_m=0,axe_range_m=0,bow_range_m=0,bow_draw_s=0,bow_arrow_speed_mps=0;
    // P3 通用动作与防御参数，具体攻击定义由 actions.yaml 加载。
    double dodge_stamina=0,dodge_invulnerable_s=0,sprint_stamina_per_s=0,stamina_regen_delay_s=0;
    double attack_hold_threshold_s=0,attack_charge_max_s=0,attack_prepare_min_s=0,attack_approach_max_s=0,attack_assist_angle_deg=0,attack_charge_damage_max=0;
    double attack_dodge_cancel_phase=0; // 攻击归一化进度小于此值才允许立即闪避
    double step_dodge_duration_s=0,step_dodge_distance_m=0,step_dodge_stamina=0,step_dodge_invulnerable_s=0;
    double jump_hold_max_s=0,jump_min_speed=0; // 蓄力时长上限与最小起跳速度
    double perfect_guard_s=0,perfect_guard_stamina=0,perfect_guard_stun_s=0,perfect_counter_window_s=0;
    double rabbit_poise=0,beast_poise=0,charge_poise_scale=0,poise_recovery_per_s=0;
    std::string starter_main_hand; // 新家园初始主手物品定义 ID，不影响已存档装备
    double guard_half_angle_deg=0,guard_stamina=0,guard_stun_s=0,stamina_regen_mps=0,counter_window_s=0,counter_damage_scale=0;
};
Config load_config(const std::filesystem::path& path);
// 游戏标签与动作意图的映射在组合层定义，模块本身不依赖 Nautilus。
namespace action_tags {
inline constexpr gamekit::action::Tags alive=1ull<<0,grounded=1ull<<1,airborne=1ull<<2,
    staggered=1ull<<3,guard_input=1ull<<4,crouch_input=1ull<<5,attacking=1ull<<6,evading=1ull<<7,
    moving=1ull<<8,sprinting=1ull<<9,guard_pose=1ull<<10,crouch_pose=1ull<<11,jump_held=1ull<<12;
}
struct ActionPolicies {gamekit::action::Policy attack,evade,jump;};
ActionPolicies load_action_policies(const std::filesystem::path& path);
// 一个动作定义只包含玩法时序、输入规则和表现语义，不依赖引擎对象。
struct AttackDefinition {
    std::string id,animation,next_action;
    uint32_t gear=0;
    bool heavy=false,entry=false,cancel_windup=false;
    double windup_s=0,active_s=0,recovery_s=0,stamina_cost=0,damage_scale=1,impact_scale=1;
    double buffer_s=0,cancel_recovery_s=0;
    uint32_t cancel_actions=0;
};
std::vector<AttackDefinition> load_attack_definitions(const std::filesystem::path& path);
class SimulationClock {
public:
    uint32_t accumulate(double elapsed_ms) noexcept;
    void reset() noexcept {accumulator_=0;}
private:
    double accumulator_=0;
};
struct PlayerInventoryView {
    nautilus_player_inventory_state state{};
    std::vector<nautilus_player_item> items;
};
struct GameSnapshot : nautilus_snapshot { std::vector<nautilus_actor> actors; };
class Game {
public:
    Game(const std::filesystem::path& root,uint32_t seed,uint64_t player_id=1,uint64_t planet_id=1,uint32_t style=NAUTILUS_FOREST);
    // 只由新宇宙初始化调用；旅行和读档使用已有玩家状态。
    void grant_starter_items();
    void set_bow_sight(Vec3 camera,Vec3 direction,Vec3 grip){bow_sight_=BowSight{camera,direction,grip};}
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
    void set_spatial_query(gamekit::spatial::SpatialQuery query) noexcept {spatial_query_=query;}
    void set_motion_provider(gamekit_surface_motion surface,gamekit_vertical_motion vertical,void* user) noexcept {
        surface_motion_=surface;vertical_motion_=vertical;motion_user_=user;
    }
    GameSnapshot snapshot() const;
    nautilus_snapshot snapshot_header() const;
    size_t actor_count() const {return actors_.size();}
    void read_actors(std::span<nautilus_actor> out) const;
    const auto& bag_names() const {return bag_names_;}
    nautilus_player_attributes player_attributes() const;
    PlayerInventoryView player_inventory() const;
    std::vector<nautilus_bush> bushes() const {return bushes_;}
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
    struct Actor {
        Pose pose,nest;
        uint64_t id=0;
        uint32_t kind=NAUTILUS_PLAYER,mode=NAUTILUS_IDLE;
        double timer=0;
        size_t target=0;
        // 硬直独立于 AI 模式：结束后继续原有逃跑/反击；冷却避免永久锁死。
        double hit_stun=0,hit_stun_cooldown=0,push_remaining_m=0,push_remaining_s=0;
        Vec3 push_direction{};
        double poise_damage=0; // 累计冲击值，超过韧性阈值才硬直
    };
    uint64_t create_actor(uint32_t kind);
    void respawn(size_t actor);
    uint32_t berries() const;
    bool add_berry(uint32_t quantity=1);
    bool take_berry();
    uint32_t item_count(uint64_t bag,std::string_view item) const;
    uint32_t player_item_count(std::string_view item) const;
    bool take_item(std::string_view item);
    gamekit::inventory::InventoryError add_player(std::string_view item,uint32_t quantity);
    std::vector<uint64_t> preferred_bags(std::string_view item) const;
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
    bool switching() const noexcept {return body_actions_.timeline.id()==switch_action;}
    nautilus_error equip_bag_item(uint64_t item_id,int32_t target_slot);
    static int gear_index(std::string_view definition);
    static constexpr std::array<std::string_view,NAUTILUS_GEAR_COUNT> gear_names={"nautilus_tool","nautilus_steel_tool","nautilus_sword","nautilus_axe","nautilus_bow","nautilus_shield","nautilus_helmet","nautilus_chest","nautilus_leggings","nautilus_boots","nautilus_ring","nautilus_leather_vest"};
    std::array<gamekit::equipment::Slot,NAUTILUS_GEAR_COUNT> gear_slots_{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_{}; // 0 空槽，其他为定义编号 + 1；实例归属由 EquipmentManager 管理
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
    bool visible(Vec3 from,Vec3 to) const noexcept;
    bool can_approach(Vec3 from,Vec3 goal) const noexcept;
    bool move_pose(Pose& pose,double distance_m,bool avoid,bool slide=false) const noexcept;
    void say(uint32_t message);
    double distance(Vec3 a,Vec3 b) const {return angular(a,b)*config_.radius;}
    float roll();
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
    const AttackDefinition* find_attack(std::string_view id) const noexcept;
    const AttackDefinition* entry_attack(uint32_t gear,bool heavy) const noexcept;
    bool can_cancel_attack(uint32_t action) const noexcept;
    uint32_t attack_cancel_mask() const noexcept;
    void process_action_requests(double dt);
    gamekit::action::Tags action_tags() const noexcept;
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
        double embedded_s=0;
    };
    std::vector<Arrow> arrows_;
    struct BowSight { Vec3 camera,direction,grip; };
    std::optional<BowSight> bow_sight_;
    uint64_t next_arrow_id_=1;
    void loose_arrow(double charge);
    void advance_arrows(double dt);
    struct ArrowContact { double distance; size_t actor; bool hit; };
    ArrowContact trace_arrow(Vec3 origin,Vec3 direction,double length) const;
    bool hit(size_t from,size_t to,const Vec3* contact=nullptr,const Arrow* arrow=nullptr);
    void prepare(size_t beast,size_t target);
    void strike();
    void sweep_attack(double previous_s,double elapsed_s);
    double attack_range() const noexcept;
    void step(double dt);
    void update_animal(size_t index,double dt);
    bool update_beast_pursuit(size_t index,double dt);
    Config config_;
    ActionPolicies action_policies_;
    std::vector<AttackDefinition> attack_definitions_; // 初始化后只读，活动定义指针在 Game 生命周期内有效
    Planet planet_;
    gamekit::character::CharacterManager characters_;
    gamekit::inventory::InventoryManager inventory_;
    gamekit::equipment::EquipmentManager equipment_{characters_,inventory_};
    gamekit::economy::EconomyManager economy_;
    uint64_t player_wallet_=0,merchant_wallet_=0,merchant_bag_=0,next_request_=1;
    gamekit::combat::Rule rule_{},bow_rule_{};
    gamekit::ai::Rule forage_rule_{},follow_rule_{};
    std::mt19937 rng_;
    std::vector<Actor> actors_=std::vector<Actor>(4);
    std::vector<uint64_t> bags_;
    std::vector<std::string> bag_names_;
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
    WeatherFrame environment_{};
    uint64_t universe_tick_=0;
    uint32_t collection_mask_=0;
    std::vector<nautilus_building> buildings_;
    double height_=0,vertical_speed_=0;
    uint32_t stance_=NAUTILUS_WALK,message_=NAUTILUS_WELCOME,flags_=0;
    int32_t walk_=0,steer_=0;
    std::optional<Vec3> walk_forward_;
    std::optional<Vec3> movement_;
    Vec3 facing_{};
    Vec3 dodge_direction_{}; // 闪避运动方向独立于身体朝向，随球面移动传递
    double jump_charge_s_=0; // 地面按住空格累计的蓄力时长，松开后清空
    bool air_jump_ready_=false,air_jump_press_=false;
    // 每条闪避指令保存按键瞬间的方向；nullopt 是原生/网页前滚，零向量表示后撤。
    struct Action { uint32_t kind; uint64_t locked_id; std::optional<Vec3> dodge_direction{}; };
    gamekit::action::Controller<Action> body_actions_; // 全身互斥组、共享单槽缓存
    std::deque<Action> actions_;
    std::optional<size_t> melee_target_, gather_target_;
    Vec3 swing_from_{}, swing_toward_{};
    double melee_step_m_=0;
    // 按键意图和准备阶段不结算伤害、不提前扣体力；同一全身动作组拥有阶段时钟。
    bool attack_input_held_=false,attack_release_pending_=false;
    double attack_hold_s_=0,attack_released_hold_s_=0,attack_approach_s_=0;
    double preparation_hold() const noexcept{return attack_release_pending_?attack_released_hold_s_:attack_hold_s_;}
    uint64_t attack_press_target_=0;
    double attack_windup_=0,attack_recovery_=0,attack_active_=0;
    uint32_t attack_gear_=0;
    bool attack_resolved_=false,attack_heavy_=false,attack_counter_=false;
    const AttackDefinition* attack_definition_=nullptr;
    uint32_t combo_step_=0;
    double stamina_regen_delay_=0,guard_age_=0;
    bool guard_held_=false,perfect_guard_used_=false;
    double attack_damage_scale_=1,attack_impact_scale_=1,guard_stun_=0,counter_left_=0;
    nautilus_weapon_sweep weapon_sweep_=nullptr;
    void* sweep_user_=nullptr;
    nautilus_shield_query shield_query_=nullptr;
    void* shield_user_=nullptr;
    bool attack_landed_=false;
    nautilus_combat_debug attack_debug_{},last_attack_debug_{}; // 固定大小诊断计数，不做额外空间查询
    std::vector<uint64_t> attack_hits_; // 同一次挥击按实例 ID 去重，重生实例也不会继承旧命中记录
    std::vector<nautilus_sweep_candidate> sweep_candidates_;
    std::vector<nautilus_sweep_contact> sweep_contacts_;
    uint64_t next_impact_id_=1;
    std::deque<nautilus_impact> impacts_;
    std::deque<nautilus_event> events_;
    SimulationClock clock_;
};
}
