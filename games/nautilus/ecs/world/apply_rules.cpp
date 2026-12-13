#include "nautilus/rules/config_document.hpp"
#include "nautilus/rules/character_config.hpp"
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
void SurfaceScene::apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& profile,bool validate_only){
    if(change.changed("runtime.significance")){
        SignificanceSystem next(load_lod_config(root));
        if(!validate_only)significance_=next;
    }
    if(change.changed("battle.action.policies")){
        auto next=load_action_policies(root);
        if(!validate_only)action_system_.set_policies(next);
    }
    if(change.changed("battle.status_effect")){
        auto next=load_status_rules(root);
        if(!validate_only)action_system_.set_status_rules(next);
    }
    if(validate_only&&change.changed("behavior.ai.tuning.charge_speed"))load_actor_definitions(root);
    if(change.changed("behavior.ai")){
        auto next=npc_system_;
        next.load_rules(root);
        if(!validate_only)npc_system_=std::move(next);
    }
    if(change.changed("battle.combat.melee")||change.changed("battle.combat.projectile")){
        auto next=combat_system_;
        next.load_rules(root);
        if(!validate_only)combat_system_=std::move(next);
    }
    const bool definitions=change.changed("battle.ability")||change.changed("battle.combat.weapons");
    const bool geometry=change.changed("battle.combat.geometry");
    if(definitions){
        // 在发布身体能力前也验证尚未生成的角色引用。
        if(validate_only&&change.changed("battle.ability.innate"))load_actor_definitions(root);
        // 引用动作定义的攻击、投射物与换装必须先结束，校验阶段就要检查所有场景。
        if(action_system_.any_attack_active()||combat_executor_.arrow_count())throw std::runtime_error("请等攻击及投射物结束");
        actors_.each<ActionState>([&](const ActorRuntime& actor,const ActionState&){
            if(action_system_.switch_phase(actor)>=0||(actor.combat&&actor.combat->sustained.kind!=AbilityKind::none))
                throw std::runtime_error("请先结束换装或防御");
        });
        AbilitySystem abilities;
        abilities.load(root);
        WeaponSystem weapons;
        weapons.load(root,abilities,inventory_system_.catalog());
        if(!weapon_system_.same_layout(weapons))throw std::runtime_error("武器能力结构变化需要重启会话");
        if(geometry)combat_executor_.validate_weapon_profiles(weapons,abilities,CombatGeometry::load(root));
        else combat_executor_.validate_weapon_profiles(weapons,abilities);
        if(!validate_only){
            action_system_.clear_definition_references();
            ability_system_=std::move(abilities);
            weapon_system_=std::move(weapons);
        }
    }
    if(geometry&&(!definitions||!validate_only))combat_executor_.replace_geometry(CombatGeometry::load(root),validate_only);
    if(change.category=="industry")world_system_.apply_industry_config(profile.industry,validate_only);
    if(validate_only)return;
    if(change.changed("progression.character")||change.changed("progression.behaviors")){
        for(auto& actor:actors_)actor.profile=domain_.profile(actor.profile.definition_id);
    }
    // 已生成的星球及已发放的资产沿用创建时的参数。
    auto next=profile;
    next.radius=config_.radius;
    next.bag_count=config_.bag_count;
    next.player_gold=config_.player_gold;
    next.merchant_gold=config_.merchant_gold;
    next.merchant_slots=config_.merchant_slots;
    next.merchant_weight_g=config_.merchant_weight_g;
    next.merchant_berries=config_.merchant_berries;
    next.merchant_seeds=config_.merchant_seeds;
    next.starter_items=config_.starter_items;
    next.starter_gear=config_.starter_gear;
    next.starter_main_hand=config_.starter_main_hand;
    next.tree_radius_m=config_.tree_radius_m;
    next.rock_radius_m=config_.rock_radius_m;
    next.house_radius_m=config_.house_radius_m;
    next.table_radius_m=config_.table_radius_m;
    next.chair_radius_m=config_.chair_radius_m;
    next.ship_radius_m=config_.ship_radius_m;
    config_=std::move(next);
}
}
