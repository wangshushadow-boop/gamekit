#pragma once
#include "nautilus/rules/home_catalog.hpp"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
namespace nautilus {
// 游戏配置独立于 Game，子系统只读取配置契约，不依赖组合对象。
struct Config {
    uint32_t schema_version=1;
    double radius,sprint_speed,crouch_speed,jump_speed,gravity,charge_height,turn_speed,
        reach,regrow,rest,melee_assist_range_m,windup,charge_speed;
    double enemy_search_duration_s,enemy_search_radius_m,enemy_assist_range_m,beast_alert_range_m,beast_charge_start_m,beast_leash_m,beast_min_chase_duration_s,beast_chase_speed_mps;
    double weapon_switch_s;
    uint32_t bag_slots;
    uint64_t bag_weight_g;
    uint64_t player_gold,merchant_gold;
    uint32_t merchant_berries,merchant_seeds,merchant_slots;
    uint64_t merchant_weight_g;
    double shop_reach;
    double resource_regrow_s;
    double player_radius_m,tree_radius_m,rock_radius_m,house_radius_m,table_radius_m,chair_radius_m,ship_radius_m;
    uint32_t starter_berries,starter_seeds,starter_wood,starter_stone,starter_benches,starter_cabins,starter_steel_tool,wild_rabbits,wild_beasts,starter_gear,bag_count;
    double dodge_duration_s,dodge_distance_m;
    std::vector<double> dodge_curve{};
    // P1 战斗时序及受击业务参数，单位与 battle.yaml 对应。
    double hit_stun_s=0,hit_stun_cooldown_s=0,knockback_m=0,knockback_s=0;
    // P3 通用动作与防御参数，具体攻击定义由 battle.yaml 加载。
    double dodge_stamina=0,dodge_invulnerable_s=0,sprint_stamina_per_s=0,stamina_regen_delay_s=0;
    double attack_hold_threshold_s=0,attack_charge_max_s=0,attack_prepare_min_s=0,attack_assist_angle_deg=0,attack_charge_damage_max=0;
    double attack_dodge_cancel_phase=0; // 攻击归一化进度小于此值才允许立即闪避
    double step_dodge_duration_s=0,step_dodge_distance_m=0,step_dodge_stamina=0,step_dodge_invulnerable_s=0;
    double jump_hold_max_s=0,jump_min_speed=0; // 蓄力时长上限与最小起跳速度
    double perfect_guard_s=0,perfect_guard_stun_s=0,perfect_counter_window_s=0;
    double human_poise=0,rabbit_poise=0,beast_poise=0,charge_poise_scale=0,poise_recovery_per_s=0;
    std::string starter_main_hand; // 新家园初始主手物品定义 ID，不影响已存档装备
    double guard_stun_s=0,stamina_regen_mps=0,counter_window_s=0,counter_damage_scale=0;
    IndustryConfig industry{};
    struct Items {
        struct Inventory {
            struct Consumable {
                std::string healing_item;
                uint32_t healing_hp{};
            } consumable;
        } inventory;
    } items;
};
inline constexpr char world_config_path[]="config/world.yaml";
// 世界规则和家园目录共用游戏数据根目录。
Config load_game_config(const std::filesystem::path& root,const std::string& generation={});
std::string planet_world_settings(const std::filesystem::path& path);


}
