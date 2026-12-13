#include "nautilus/rules/ability_definitions.hpp"
#include "nautilus/ecs/world/surface_scene.hpp"
#include "nautilus/ecs/components/ability_execution.hpp"
#include "nautilus/ecs/components/state_controller.hpp"
#include "nautilus/ecs/components/action.hpp"
#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/nautilus_api.h"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/systems/ability_system.hpp"
#include "nautilus/ecs/systems/combat_geometry.hpp"
#include "nautilus/ecs/systems/significance_system.hpp"
#include "nautilus/ecs/systems/weapon_system.hpp"
#include <yaml-cpp/yaml.h>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>

namespace nautilus {
void SurfaceScene::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    if(path=="config/runtime/lod.yaml"){
        SignificanceSystem next(load_lod_config(root/path));
        if(!validate_only)significance_=next;
    }else if(path=="config/action/policies.yaml"){
        auto next=load_action_policies(root/path);
        if(!validate_only)action_system_.set_policies(next);
    }else if(path=="config/combat/status_effects.yaml"){
        auto next=load_status_rules(root/path);
        if(!validate_only)action_system_.set_status_rules(next);
    }else if(path=="config/action/groups.yaml"){
        auto next=load_group_rules(root/path);
        // 全部角色都能切换动作组后再统一提交。
        actors_.each<ActionState>([&](const ActorRuntime&,const ActionState& action){
            auto candidate=action.state;
            if(!candidate.configure(next))throw std::runtime_error("新动作组规则与运行中的动作冲突");
        });
        if(!validate_only){
            group_rules_=next;
            actors_.each<ActionState>([&](ActorRuntime&,ActionState& action){action.state.configure(next);});
        }
    }else if(path=="config/actors/ai/enemy.yaml"||path=="config/actors/ai/combat.yaml"||path=="config/actors/ai/forage.yaml"||path=="config/actors/ai/follow.yaml"){
        auto next=npc_system_;next.load_rules(root);
        if(!validate_only)npc_system_=std::move(next);
    }else if(path=="combat.yaml"||path=="config/combat/projectile.yaml"){
        auto next=combat_system_;next.load_rules(root);
        if(!validate_only)combat_system_=std::move(next);
    }else if(path=="config/combat/movesets.yaml"||path=="config/combat/innate.yaml"){
        AbilitySystem abilities;abilities.load(root);
        WeaponSystem weapons;weapons.load(root,abilities,inventory_system_.catalog());
        combat_executor_.validate_weapon_profiles(weapons,abilities);
        if(!validate_only){
            if(action_system_.any_attack_active()||combat_executor_.arrow_count())throw std::runtime_error("请等攻击结束");
            action_system_.clear_definition_references();
            ability_system_=std::move(abilities);weapon_system_=std::move(weapons);
        }
    }else throw std::runtime_error("未知规则配置");
}
void SurfaceScene::apply_tuning(uint32_t domain,const char* yaml,bool validate_only){
    if(domain==NAUTILUS_TUNING_NPC_COMBAT){
        const auto docs=YAML::LoadAll(yaml);
        if(docs.size()!=1)throw std::runtime_error("需要一个人形敌人战术配置文档");
        npc_system_.load_combat_tactics(docs.front(),validate_only);
        return;
    }
    if(domain==NAUTILUS_TUNING_GEOMETRY){
        const auto docs=YAML::LoadAll(yaml);
        if(docs.size()!=1)throw std::runtime_error("需要一个几何配置文档");
        combat_executor_.replace_geometry(CombatGeometry::parse(docs.front()),validate_only);
        return;
    }
    if(domain==NAUTILUS_TUNING_WEAPONS){
        auto candidate=weapon_system_;
        candidate.load_yaml(yaml,ability_system_,inventory_system_.catalog());
        // 只热更新数值/动画；结构变化需重建会话，避免旧装备和客户端缓存失效。
        if(!weapon_system_.same_layout(candidate))throw std::runtime_error("武器能力结构变化需要重启会话");
        combat_executor_.validate_weapon_profiles(candidate,ability_system_);
        if(validate_only)return;
        if(action_system_.any_attack_active()||combat_executor_.arrow_count())throw std::runtime_error("请等攻击及投射物结束");
        actors_.each<ActionState>([&](const ActorRuntime& actor,const ActionState&){
            if(action_system_.switch_phase(actor)>=0||(actor.combat&&actor.combat->sustained.kind!=AbilityKind::none))
                throw std::runtime_error("请先结束换装或防御");
        });
        weapon_system_=std::move(candidate);
        return;
    }
    if(domain>NAUTILUS_TUNING_WEAPONS)throw std::runtime_error("未知调参领域");
    if(domain==NAUTILUS_TUNING_ACTIONS){
        auto candidate=ability_system_;
        candidate.replace_actions(parse_attacks_yaml(yaml));
        // 热更新也必须通过实际骨骼资源校验，失败时原定义保持有效。
        combat_executor_.validate_pose_sampler(candidate);
        if(validate_only)return;
        // 先完整校验引用；活动动作结束后才替换定义，避免悬空指针。
        if(action_system_.any_attack_active())throw std::runtime_error("请等当前角色攻击结束");
        action_system_.clear_definition_references();
        ability_system_=std::move(candidate);
        return;
    }
    auto next=parse_world_yaml(yaml);
    const auto starter=inventory_system_.gear_index(next.starter_main_hand);
    if(starter<0||inventory_system_.gear_slot(starter)!=NAUTILUS_SLOT_MAIN_HAND)throw std::runtime_error("初始主手物品非法");
    if(validate_only)return;
    // 创建期字段对应现有实例或已生成的地形，调参时保留其权威值。
    next.schema_version=config_.schema_version;
    next.radius=config_.radius;
    next.bag_count=config_.bag_count;
    next.bag_slots=config_.bag_slots;
    next.bag_weight_g=config_.bag_weight_g;
    next.player_gold=config_.player_gold;
    next.merchant_gold=config_.merchant_gold;
    next.merchant_slots=config_.merchant_slots;
    next.merchant_weight_g=config_.merchant_weight_g;
    next.merchant_berries=config_.merchant_berries;
    next.merchant_seeds=config_.merchant_seeds;
    next.wild_rabbits=config_.wild_rabbits;
    next.wild_beasts=config_.wild_beasts;
    next.starter_berries=config_.starter_berries;
    next.starter_seeds=config_.starter_seeds;
    next.starter_wood=config_.starter_wood;
    next.starter_stone=config_.starter_stone;
    next.starter_benches=config_.starter_benches;
    next.starter_cabins=config_.starter_cabins;
    next.starter_steel_tool=config_.starter_steel_tool;
    next.starter_gear=config_.starter_gear;
    next.starter_main_hand=config_.starter_main_hand;
    next.tree_radius_m=config_.tree_radius_m;
    next.rock_radius_m=config_.rock_radius_m;
    next.house_radius_m=config_.house_radius_m;
    next.home=config_.home;
    next.table_radius_m=config_.table_radius_m;
    next.chair_radius_m=config_.chair_radius_m;
    next.ship_radius_m=config_.ship_radius_m;
    config_=std::move(next);
}
}
