#include "nautilus/nautilus_game.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <unordered_set>
#include <string>
namespace nautilus {
Config load_config(const std::filesystem::path& path) {
    std::ifstream in(path);
    if(!in)throw std::runtime_error("world.yaml 不可读");
    const auto docs=YAML::LoadAll(in);
    if(docs.size()!=1||!docs[0].IsMap())throw std::runtime_error("world.yaml 格式无效");
    const auto& n=docs[0];
    const std::unordered_set<std::string> keys{"schema_version","radius","sprint_speed","crouch_speed","jump_speed","gravity",
        "charge_height","guard_damage_factor","turn_speed","reach","regrow","rest","melee_assist_range_m","tool_windup","tool_recovery","windup","charge_speed",
        "bag_slots","bag_weight_g","player_gold","merchant_gold","merchant_berries","merchant_seeds","merchant_slots","merchant_weight_g","shop_reach","resource_regrow_s","bench_wood","cabin_wood","cabin_stone",
        "player_radius_m","tree_radius_m","rock_radius_m","house_radius_m","bench_radius_m","cabin_radius_m","table_radius_m","chair_radius_m","ship_radius_m",
        "starter_berries","starter_seeds","starter_wood","starter_stone","starter_benches","starter_cabins","starter_steel_tool","wild_rabbits","wild_beasts","starter_gear","bag_count","dodge_duration_s","dodge_distance_m","dodge_curve",
        "sword_windup_s","sword_recovery_s","attack_active_s","hit_stun_s","hit_stun_cooldown_s","knockback_m","knockback_s"};
    std::unordered_set<std::string> seen;
    for(const auto& e:n){const auto k=e.first.as<std::string>();if(!keys.contains(k)||!seen.insert(k).second)throw std::runtime_error("未知或重复字段: "+k);}
    if(seen.size()!=keys.size())throw std::runtime_error("缺少世界配置字段");
    auto number=[&](const char* k){
        const auto v=n[k];
        if(!v.IsScalar()||(v.Tag()!="?"&&v.Tag()!="tag:yaml.org,2002:int"&&v.Tag()!="tag:yaml.org,2002:float"))
            throw std::runtime_error("非数值配置");
        const double x=v.as<double>();
        if(!std::isfinite(x)||x<0)throw std::runtime_error("世界配置数值超限");
        return x;
    };
    auto integer=[&](const char* k){const auto x=number(k);if(std::floor(x)!=x||x>UINT32_MAX)throw std::runtime_error("需要整数");return static_cast<uint32_t>(x);};
    Config c{integer("schema_version"),number("radius"),number("sprint_speed"),number("crouch_speed"),number("jump_speed"),
        number("gravity"),number("charge_height"),number("guard_damage_factor"),number("turn_speed"),number("reach"),number("regrow"),
        number("rest"),number("melee_assist_range_m"),number("tool_windup"),number("tool_recovery"),number("windup"),number("charge_speed"),
        integer("bag_slots"),integer("bag_weight_g"),integer("player_gold"),integer("merchant_gold"),
        integer("merchant_berries"),integer("merchant_seeds"),integer("merchant_slots"),integer("merchant_weight_g"),number("shop_reach"),number("resource_regrow_s"),integer("bench_wood"),integer("cabin_wood"),integer("cabin_stone"),
        number("player_radius_m"),number("tree_radius_m"),number("rock_radius_m"),number("house_radius_m"),number("bench_radius_m"),number("cabin_radius_m"),number("table_radius_m"),number("chair_radius_m"),number("ship_radius_m"),
        integer("starter_berries"),integer("starter_seeds"),integer("starter_wood"),integer("starter_stone"),integer("starter_benches"),integer("starter_cabins"),integer("starter_steel_tool"),integer("wild_rabbits"),integer("wild_beasts"),integer("starter_gear"),integer("bag_count"),number("dodge_duration_s"),number("dodge_distance_m")};
    c.sword_windup_s=number("sword_windup_s");c.sword_recovery_s=number("sword_recovery_s");
    c.attack_active_s=number("attack_active_s");c.hit_stun_s=number("hit_stun_s");
    c.hit_stun_cooldown_s=number("hit_stun_cooldown_s");c.knockback_m=number("knockback_m");c.knockback_s=number("knockback_s");
    // 命中窗口包含在原有命中后时长内；确保至少覆盖一个固定逻辑步。
    if(c.sword_windup_s<.02||c.attack_active_s<.02||c.attack_active_s>=c.sword_recovery_s||
        c.attack_active_s>=c.tool_recovery||c.hit_stun_cooldown_s<c.hit_stun_s||
        c.knockback_s<.02||c.knockback_s>c.hit_stun_s||c.knockback_m>5)
        throw std::runtime_error("战斗反馈配置非法");
    const auto curve=n["dodge_curve"];
    if(!curve.IsSequence()||curve.size()<2||c.dodge_duration_s<=0||
        c.dodge_distance_m<=0)throw std::runtime_error("闪避配置非法");
    c.dodge_curve.resize(curve.size());
    for(size_t i=0;i<c.dodge_curve.size();++i){
        const double sample=curve[i].as<double>();
        if(!std::isfinite(sample)||sample<0||sample>1||(i&&sample<c.dodge_curve[i-1]))
            throw std::runtime_error("闪避曲线非法");
        c.dodge_curve[i]=sample;
    }
    if(c.dodge_curve.front()!=0||c.dodge_curve.back()!=1)throw std::runtime_error("闪避曲线端点非法");
    // 背包索引用有符号 32 位表示；快照角色数包含玩家和三只初始动物。
    if(!c.bag_count||c.bag_count>INT32_MAX||uint64_t(c.wild_rabbits)+c.wild_beasts>UINT32_MAX-4)
        throw std::runtime_error("角色数量或背包数量无法用接口字段表示");
    if(c.schema_version!=1||c.radius<=0||c.gravity<=0||c.regrow<=0||c.rest<=0||c.melee_assist_range_m<=0||c.tool_windup<=0||c.tool_recovery<=0||
        c.windup<=0||c.guard_damage_factor>1||!c.bag_slots||!c.bag_weight_g||!c.merchant_slots||!c.merchant_weight_g||c.shop_reach<=0||c.resource_regrow_s<=0||!c.bench_wood||!c.cabin_wood||!c.cabin_stone)
        throw std::runtime_error("世界配置非法");
    for(double r:{c.player_radius_m,c.tree_radius_m,c.rock_radius_m,c.house_radius_m,c.bench_radius_m,c.cabin_radius_m,c.table_radius_m,c.chair_radius_m,c.ship_radius_m})
        if(r<=0)throw std::runtime_error("障碍物碰撞半径非法");
    return c;
}
}
