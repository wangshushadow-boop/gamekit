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
        "charge_height","guard_damage_factor","turn_speed","reach","regrow","rest","tool_windup","tool_recovery","windup","charge_speed",
        "bag_slots","bag_weight_g","tool_bag_weight_g","player_gold","merchant_gold","merchant_berries","merchant_seeds","merchant_slots","merchant_weight_g","shop_reach","day_length_s","resource_regrow_s","bench_wood","cabin_wood","cabin_stone"};
    std::unordered_set<std::string> seen;
    for(const auto& e:n){const auto k=e.first.as<std::string>();if(!keys.contains(k)||!seen.insert(k).second)throw std::runtime_error("未知或重复字段: "+k);}
    if(seen.size()!=keys.size())throw std::runtime_error("缺少世界配置字段");
    auto number=[&](const char* k){
        const auto v=n[k];
        if(!v.IsScalar()||(v.Tag()!="?"&&v.Tag()!="tag:yaml.org,2002:int"&&v.Tag()!="tag:yaml.org,2002:float"))
            throw std::runtime_error("非数值配置");
        const double x=v.as<double>();
        if(!std::isfinite(x)||x<0||x>1e9)throw std::runtime_error("世界配置数值超限");
        return x;
    };
    auto integer=[&](const char* k){const auto x=number(k);if(std::floor(x)!=x)throw std::runtime_error("需要整数");return static_cast<uint32_t>(x);};
    Config c{integer("schema_version"),number("radius"),number("sprint_speed"),number("crouch_speed"),number("jump_speed"),
        number("gravity"),number("charge_height"),number("guard_damage_factor"),number("turn_speed"),number("reach"),number("regrow"),
        number("rest"),number("tool_windup"),number("tool_recovery"),number("windup"),number("charge_speed"),
        integer("bag_slots"),integer("bag_weight_g"),integer("tool_bag_weight_g"),integer("player_gold"),integer("merchant_gold"),
        integer("merchant_berries"),integer("merchant_seeds"),integer("merchant_slots"),integer("merchant_weight_g"),number("shop_reach"),number("day_length_s"),number("resource_regrow_s"),integer("bench_wood"),integer("cabin_wood"),integer("cabin_stone")};
    if(c.schema_version!=1||c.radius<=0||c.gravity<=0||c.regrow<=0||c.rest<=0||c.tool_windup<=0||c.tool_recovery<=0||
        c.windup<=0||c.guard_damage_factor>1||!c.bag_slots||!c.bag_weight_g||!c.tool_bag_weight_g||!c.merchant_slots||!c.merchant_weight_g||c.shop_reach<=0||c.day_length_s<=0||c.resource_regrow_s<=0||!c.bench_wood||!c.cabin_wood||!c.cabin_stone)
        throw std::runtime_error("世界配置非法");
    return c;
}
}
