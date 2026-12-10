#include "nautilus/nautilus_game.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <algorithm>
#include <fstream>
#include "gamekit/character/template_loader.hpp"
#include <stdexcept>
#include <unordered_set>
#include <string>
namespace nautilus {
static Config parse_world(const std::vector<YAML::Node>& docs) {
    if(docs.size()!=1||!docs[0].IsMap())throw std::runtime_error("world.yaml 格式无效");
    const auto& n=docs[0];
    const std::unordered_set<std::string> keys{"schema_version","radius","sprint_speed","crouch_speed","jump_speed","gravity",
        "charge_height","turn_speed","reach","regrow","rest","melee_assist_range_m","windup","charge_speed",
        "enemy_search_duration_s","enemy_search_radius_m","enemy_assist_range_m","beast_alert_range_m","beast_charge_start_m","beast_leash_m","beast_min_chase_duration_s","beast_chase_speed_mps","weapon_switch_s",
        "bag_slots","bag_weight_g","player_gold","merchant_gold","merchant_berries","merchant_seeds","merchant_slots","merchant_weight_g","shop_reach","resource_regrow_s",
        "player_radius_m","tree_radius_m","rock_radius_m","house_radius_m","table_radius_m","chair_radius_m","ship_radius_m",
        "starter_berries","starter_seeds","starter_wood","starter_stone","starter_benches","starter_cabins","starter_steel_tool","wild_rabbits","wild_beasts","starter_gear","bag_count","dodge_duration_s","dodge_distance_m","dodge_curve",
        "hit_stun_s","hit_stun_cooldown_s","knockback_m","knockback_s","guard_stun_s","stamina_regen_mps","counter_window_s","counter_damage_scale","dodge_stamina","dodge_invulnerable_s","sprint_stamina_per_s","stamina_regen_delay_s","perfect_guard_s","perfect_guard_stun_s","perfect_counter_window_s","human_poise","rabbit_poise","beast_poise","charge_poise_scale","poise_recovery_per_s","starter_main_hand","attack_dodge_cancel_phase","step_dodge_duration_s","step_dodge_distance_m","step_dodge_stamina","step_dodge_invulnerable_s","jump_hold_max_s","jump_min_speed","attack_hold_threshold_s","attack_charge_max_s","attack_prepare_min_s","attack_assist_angle_deg","attack_charge_damage_max"};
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
        number("gravity"),number("charge_height"),number("turn_speed"),number("reach"),number("regrow"),
        number("rest"),number("melee_assist_range_m"),number("windup"),number("charge_speed"),
        number("enemy_search_duration_s"),number("enemy_search_radius_m"),number("enemy_assist_range_m"),number("beast_alert_range_m"),number("beast_charge_start_m"),number("beast_leash_m"),number("beast_min_chase_duration_s"),number("beast_chase_speed_mps"),number("weapon_switch_s"),
        integer("bag_slots"),integer("bag_weight_g"),integer("player_gold"),integer("merchant_gold"),
        integer("merchant_berries"),integer("merchant_seeds"),integer("merchant_slots"),integer("merchant_weight_g"),number("shop_reach"),number("resource_regrow_s"),
        number("player_radius_m"),number("tree_radius_m"),number("rock_radius_m"),number("house_radius_m"),number("table_radius_m"),number("chair_radius_m"),number("ship_radius_m"),
        integer("starter_berries"),integer("starter_seeds"),integer("starter_wood"),integer("starter_stone"),integer("starter_benches"),integer("starter_cabins"),integer("starter_steel_tool"),integer("wild_rabbits"),integer("wild_beasts"),integer("starter_gear"),integer("bag_count"),number("dodge_duration_s"),number("dodge_distance_m")};
    if(c.weapon_switch_s<.04||c.weapon_switch_s>3)throw std::runtime_error("换装动作时长无效");
    if(c.beast_chase_speed_mps<=0||c.beast_charge_start_m<=0||c.charge_speed<=0||
       c.beast_charge_start_m>c.charge_speed*.8||c.beast_charge_start_m>=c.beast_alert_range_m||
       c.beast_alert_range_m>=c.beast_leash_m)
        throw std::runtime_error("壳角兽追击距离或速度非法");
    c.hit_stun_s=number("hit_stun_s");c.hit_stun_cooldown_s=number("hit_stun_cooldown_s");
    c.knockback_m=number("knockback_m");c.knockback_s=number("knockback_s");
    c.guard_stun_s=number("guard_stun_s");c.stamina_regen_mps=number("stamina_regen_mps");
    c.counter_window_s=number("counter_window_s");c.counter_damage_scale=number("counter_damage_scale");
    c.dodge_stamina=number("dodge_stamina");
    c.attack_dodge_cancel_phase=number("attack_dodge_cancel_phase");
    c.attack_hold_threshold_s=number("attack_hold_threshold_s");c.attack_charge_max_s=number("attack_charge_max_s");
    c.attack_prepare_min_s=number("attack_prepare_min_s");
    c.attack_assist_angle_deg=number("attack_assist_angle_deg");c.attack_charge_damage_max=number("attack_charge_damage_max");
    if(c.attack_hold_threshold_s<.02||c.attack_charge_max_s<=c.attack_hold_threshold_s||c.attack_charge_max_s>5||
       c.attack_prepare_min_s<.02||c.attack_prepare_min_s>c.attack_hold_threshold_s||
       c.attack_assist_angle_deg<=0||c.attack_assist_angle_deg>180||c.attack_charge_damage_max<1)
        throw std::runtime_error("攻击准备配置非法");
    c.step_dodge_duration_s=number("step_dodge_duration_s");c.step_dodge_distance_m=number("step_dodge_distance_m");
    c.step_dodge_stamina=number("step_dodge_stamina");c.step_dodge_invulnerable_s=number("step_dodge_invulnerable_s");
    c.jump_hold_max_s=number("jump_hold_max_s");c.jump_min_speed=number("jump_min_speed");
    if(c.attack_dodge_cancel_phase>1||c.step_dodge_duration_s<.02||c.step_dodge_distance_m<=0||
       c.step_dodge_stamina<=0||c.step_dodge_invulnerable_s>c.step_dodge_duration_s||
       c.jump_hold_max_s<.02||c.jump_min_speed<=0||c.jump_min_speed>c.jump_speed)
        throw std::runtime_error("闪避或可变跳跃配置非法");
    c.dodge_invulnerable_s=number("dodge_invulnerable_s");
    c.sprint_stamina_per_s=number("sprint_stamina_per_s");
    c.stamina_regen_delay_s=number("stamina_regen_delay_s");
    c.perfect_guard_s=number("perfect_guard_s");
    c.perfect_guard_stun_s=number("perfect_guard_stun_s");
    c.perfect_counter_window_s=number("perfect_counter_window_s");
    c.human_poise=number("human_poise");
    c.rabbit_poise=number("rabbit_poise");
    c.beast_poise=number("beast_poise");
    c.charge_poise_scale=number("charge_poise_scale");
    c.poise_recovery_per_s=number("poise_recovery_per_s");
    c.starter_main_hand=n["starter_main_hand"].as<std::string>();
    if(c.starter_main_hand.empty()||c.starter_main_hand.size()>=64)throw std::runtime_error("初始主手物品 ID 非法");
    if(c.hit_stun_s<=0||c.hit_stun_cooldown_s<c.hit_stun_s||c.knockback_s<.02||c.knockback_s>c.hit_stun_s||
       c.knockback_m>5||c.counter_damage_scale<1||
       c.dodge_stamina<=0||c.dodge_invulnerable_s>c.dodge_duration_s||c.perfect_guard_s<=0||
       c.perfect_counter_window_s<c.counter_window_s||
       c.human_poise<=0||c.rabbit_poise<=0||c.beast_poise<=0||c.charge_poise_scale<1||c.poise_recovery_per_s<=0)
        throw std::runtime_error("P3 战斗配置非法");
    const auto curve=n["dodge_curve"];
    if(!curve.IsSequence()||curve.size()<2||curve.size()>NAUTILUS_MOTION_CURVE_MAX||c.dodge_duration_s<=0||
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
    if(c.schema_version!=1||c.radius<=0||c.gravity<=0||c.regrow<=0||c.rest<=0||c.melee_assist_range_m<=0||
        c.windup<=0||!c.bag_slots||!c.bag_weight_g||!c.merchant_slots||!c.merchant_weight_g||c.shop_reach<=0||c.resource_regrow_s<=0)
        throw std::runtime_error("世界配置非法");
    for(double r:{c.player_radius_m,c.tree_radius_m,c.rock_radius_m,c.house_radius_m,c.table_radius_m,c.chair_radius_m,c.ship_radius_m})
        if(r<=0)throw std::runtime_error("障碍物碰撞半径非法");
    return c;
}

// 玩家资产由宇宙拥有。这里只取首次生成星球时使用的世界字段。
static constexpr const char* planet_keys[]={"radius","wild_rabbits","wild_beasts","merchant_gold","merchant_slots","merchant_weight_g","merchant_berries","merchant_seeds","tree_radius_m","rock_radius_m","house_radius_m","table_radius_m","chair_radius_m","ship_radius_m"};
std::string planet_world_settings(const std::filesystem::path& path){
    const auto world=YAML::LoadFile(path.string());YAML::Node selected;
    for(auto key:planet_keys)selected[key]=world[key];
    return YAML::Dump(selected);
}
Config load_config(const std::filesystem::path& path,const std::string& generation){
    std::ifstream in(path);
    if(!in)throw std::runtime_error("world.yaml 不可读");
    auto docs=YAML::LoadAll(in);
    if(!generation.empty()){
        const auto stored=YAML::Load(generation);
        if(docs.size()!=1||!stored.IsMap()||stored.size()!=std::size(planet_keys))throw std::runtime_error("星球创建配置非法");
        for(auto key:planet_keys){if(!stored[key])throw std::runtime_error("缺少星球创建参数");docs[0][key]=stored[key];}
    }
    auto config = parse_world(docs);
    config.home = load_home_catalog(path.parent_path()/"templates/home/catalog.yaml");
    return config;
}

static gamekit::action::Tags parse_state_tags(const YAML::Node& list){
    namespace tag=nautilus::action_tags;
        if(!list.IsSequence())throw std::runtime_error("动作标签必须为序列");
        gamekit::action::Tags mask=0;
        for(const auto& row:list){
            const auto name=row.as<std::string>();
            const gamekit::action::Tags bit=name=="alive"?tag::alive:name=="grounded"?tag::grounded:
                name=="airborne"?tag::airborne:name=="staggered"?tag::staggered:name=="guard_input"?tag::guard_input:
                name=="crouch_input"?tag::crouch_input:name=="attacking"?tag::attacking:name=="evading"?tag::evading:
                name=="moving"?tag::moving:name=="sprinting"?tag::sprinting:name=="guard_pose"?tag::guard_pose:
                name=="crouch_pose"?tag::crouch_pose:name=="jump_held"?tag::jump_held:
                name=="dead"?tag::dead:name=="charging"?tag::charging:name=="switching"?tag::switching:
                name=="armed"?tag::armed:name=="guard_capable"?tag::guard_capable:name=="projectile_capable"?tag::projectile_capable:
                name=="invulnerable"?tag::invulnerable:name=="super_armor"?tag::super_armor:
                name=="poise_boosted"?tag::poise_boosted:name=="movement_restricted"?tag::movement_restricted:0;
            if(!bit||(mask&bit))throw std::runtime_error("未知或重复动作标签："+name);
            mask|=bit;
        }
        return mask;
}

static std::vector<AttackDefinition> parse_attacks(const std::vector<YAML::Node>& docs){
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||!docs[0]["schema_version"]||
       docs[0]["schema_version"].as<uint32_t>()!=3||!docs[0]["actions"].IsSequence())
        throw std::runtime_error("actions.yaml 格式非法");
    const auto rows=docs[0]["actions"];
    if(rows.size()==0||rows.size()>128)throw std::runtime_error("动作数量非法");
    const std::unordered_set<std::string> fields{"id","animation","next_action","moveset","heavy","entry","cancel_windup",
        "windup_s","active_s","recovery_s","stamina_cost","damage_scale","impact_scale","buffer_s","cancel_recovery_s","movement_scale","cancel_actions","required_tags","blocked_tags","granted_tags"};
    std::vector<AttackDefinition> result;
    std::unordered_set<std::string> ids;
    for(const auto& row:rows){
        if(!row.IsMap())throw std::runtime_error("动作必须为映射");
        std::unordered_set<std::string> seen;
        for(const auto& e:row){const auto key=e.first.as<std::string>();if(!fields.contains(key)||!seen.insert(key).second)throw std::runtime_error("动作未知或重复字段："+key);}
        if(seen.size()!=fields.size())throw std::runtime_error("动作字段缺失");
        auto number=[&](const char* key){
            const auto v=row[key].as<double>();
            if(!std::isfinite(v)||v<0||v>100)throw std::runtime_error("动作数值非法");
            return v;
        };
        AttackDefinition a;
        a.id=row["id"].as<std::string>();a.animation=row["animation"].as<std::string>();a.next_action=row["next_action"].as<std::string>();
        a.moveset=row["moveset"].as<std::string>();a.heavy=row["heavy"].as<bool>();a.entry=row["entry"].as<bool>();a.cancel_windup=row["cancel_windup"].as<bool>();
        a.windup_s=number("windup_s");a.active_s=number("active_s");a.recovery_s=number("recovery_s");
        a.stamina_cost=number("stamina_cost");a.damage_scale=number("damage_scale");a.impact_scale=number("impact_scale");
        a.buffer_s=number("buffer_s");a.cancel_recovery_s=number("cancel_recovery_s");a.movement_scale=number("movement_scale");
        a.required_tags=parse_state_tags(row["required_tags"]);a.blocked_tags=parse_state_tags(row["blocked_tags"]);a.granted_tags=parse_state_tags(row["granted_tags"]);
        if((a.required_tags&a.blocked_tags)||(a.granted_tags&~(action_tags::invulnerable|action_tags::super_armor)))throw std::runtime_error("逐招状态标签非法："+a.id);
        if(!row["cancel_actions"].IsSequence())throw std::runtime_error("动作取消配置非法");
        for(const auto& item:row["cancel_actions"]){
            const auto name=item.as<std::string>();
            const uint32_t flag=name=="dodge"?NAUTILUS_CANCEL_DODGE:name=="guard"?NAUTILUS_CANCEL_GUARD:
                name=="move"?NAUTILUS_CANCEL_MOVE:name=="jump"?NAUTILUS_CANCEL_JUMP:0;
            if(!flag||(a.cancel_actions&flag))throw std::runtime_error("未知或重复取消动作");
            a.cancel_actions|=flag;
        }
        if(a.id.empty()||a.id.size()>=48||a.animation.empty()||a.animation.size()>=48||!ids.insert(a.id).second||
           a.moveset.empty()||a.windup_s<.02||a.active_s<.02||a.recovery_s<.02||
           a.windup_s+a.active_s+a.recovery_s>10||a.damage_scale<=0||a.impact_scale<=0||a.impact_scale>5||
           a.buffer_s>a.windup_s+a.active_s+a.recovery_s+1e-9||a.cancel_recovery_s>a.recovery_s||a.movement_scale>1||(a.heavy&&!a.next_action.empty()))
            throw std::runtime_error("动作参数非法："+a.id);
        result.push_back(std::move(a));
    }
    // 动作入口与装备解耦；显式入口与动作集引用由 AbilitySystem 校验。
    std::unordered_set<std::string> reachable;
    for(const auto& first:result)if(first.entry){
        const AttackDefinition* a=&first;
        std::unordered_set<std::string> chain;
        while(a){
            if(!chain.insert(a->id).second||!reachable.insert(a->id).second)throw std::runtime_error("连击循环或重复引用");
            if(a->next_action.empty())break;
            const auto next=std::find_if(result.begin(),result.end(),[&](const auto& b){return b.id==a->next_action;});
            if(next==result.end()||next->entry||next->heavy||next->moveset!=a->moveset)throw std::runtime_error("无效连击后继");
            a=&*next;
        }
    }
    if(reachable.size()!=result.size())throw std::runtime_error("不可达的动作定义");
    return result;
}
std::vector<AttackDefinition> load_attack_definitions(const std::filesystem::path& path){
    return parse_attacks(YAML::LoadAllFromFile(path.string()));
}

void Game::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    if(path=="templates/performance.yaml"){
        SystemScheduler next(load_performance_config(root/path));
        if(!validate_only){scheduler_=next;world_system_.rebuild_spatial();world_system_.refresh_obstacles();}
    }else if(path=="templates/lod.yaml"){
        SignificanceSystem next(load_lod_config(root/path));
        if(!validate_only)significance_=next;
    }else if(path=="templates/action/policies.yaml"){
        auto next=load_action_policies(root/path);
        if(!validate_only)action_system_.set_policies(next);
    }else if(path=="templates/status/effects.yaml"){
        auto next=load_status_rules(root/path);
        if(!validate_only)action_system_.set_status_rules(next);
    }else if(path=="templates/action/groups.yaml"){
        auto next=load_group_rules(root/path);
        if(!validate_only){group_rules_=next;for(auto& actor:actors_)actor.state.configure(next);}
    }else if(path=="templates/ai/combat.yaml"||path=="templates/ai/forage.yaml"||path=="templates/ai/follow.yaml"){
        auto next=npc_system_;next.load_rules(root);
        if(!validate_only)npc_system_=std::move(next);
    }else if(path=="combat.yaml"||path=="templates/combat/projectile.yaml"){
        auto next=combat_system_;next.load_rules(root);
        if(!validate_only)combat_system_=std::move(next);
    }else if(path=="templates/combat/movesets.yaml"||path=="templates/combat/innate.yaml"){
        AbilitySystem abilities;abilities.load(root);
        WeaponSystem weapons;weapons.load(root,abilities,inventory_system_.catalog());
        combat_executor_.validate_weapon_profiles(weapons,abilities);
        if(!validate_only){
            if(action_system_.any_attack_active()||combat_executor_.arrow_count())throw std::runtime_error("请等攻击结束");
            action_system_.clear_definition_references();
            ability_system_=std::move(abilities);weapon_system_=std::move(weapons);
        }
    }else if(std::filesystem::path(path).parent_path()=="templates/character"){
        auto candidate=gamekit::character::load_template(root/path);
        if(!candidate||candidate.value.id!="nautilus_"+std::filesystem::path(path).stem().string()||
           characters_.replace_template(std::move(candidate.value),validate_only)!=gamekit::character::CharacterError::none)
            throw std::runtime_error("角色模板无效");
    }else if(std::filesystem::path(path).parent_path()=="templates/equipment"||std::filesystem::path(path).parent_path()=="templates/inventory"){
        inventory_system_.apply_template(root,path,combat_executor_.geometry(),validate_only);
    }else if(path=="templates/economy/shop.yaml"){
        economy_system_.apply_prices(root,validate_only);
    }else throw std::runtime_error("未知规则配置");
}
void Game::apply_tuning(uint32_t domain,const char* yaml,bool validate_only){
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
        for(const auto& actor:actors_)if(action_system_.switch_phase(actor)>=0||(actor.combat&&actor.combat->sustained.kind!=AbilityKind::none))
            throw std::runtime_error("请先结束换装或防御");
        weapon_system_=std::move(candidate);
        return;
    }
    if(domain>NAUTILUS_TUNING_WEAPONS)throw std::runtime_error("未知调参领域");
    const auto docs=YAML::LoadAll(yaml);
    if(domain==NAUTILUS_TUNING_ACTIONS){
        auto candidate=ability_system_;
        candidate.replace_actions(parse_attacks(docs));
        // 热更新也必须通过实际骨骼资源校验，失败时原定义保持有效。
        combat_executor_.validate_pose_sampler(candidate);
        if(validate_only)return;
        // 先完整校验引用；活动动作结束后才替换定义，避免悬空指针。
        if(action_system_.any_attack_active())throw std::runtime_error("请等当前角色攻击结束");
        action_system_.clear_definition_references();
        ability_system_=std::move(candidate);
        return;
    }
    auto next=parse_world(docs);
    const auto starter=inventory_system_.gear_index(next.starter_main_hand);
    if(starter<0||inventory_system_.gear_slot(starter)!=gamekit::equipment::Slot::main_hand)throw std::runtime_error("初始主手物品非法");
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

ActionPolicies load_action_policies(const std::filesystem::path& path){
    const auto docs=YAML::LoadAllFromFile(path.string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=9||docs[0]["schema_version"].as<uint32_t>()!=2)
        throw std::runtime_error("动作准入配置非法");
    const auto parse=[&](const char* name,ActionGroup expected){
        const auto row=docs[0][name];
        if(!row.IsMap()||row.size()!=5||!row["priority"]||!row["required_tags"]||!row["blocked_tags"]||!row["granted_tags"]||!row["group"])
            throw std::runtime_error("动作准入字段非法");
        const auto group=row["group"].as<std::string>();
        const auto parsed=group=="body"?ActionGroup::body:group=="equipment"?ActionGroup::equipment:ActionGroup::none;
        if((group!="body"&&group!="equipment"&&group!="none")||parsed!=expected)throw std::runtime_error("动作组非法");
        ActionRule rule{{row["priority"].as<uint32_t>(),parse_state_tags(row["required_tags"]),parse_state_tags(row["blocked_tags"])},
            parse_state_tags(row["granted_tags"]),parsed};
        // 只允许动作授予动作/效果标签，不可伪造装备、生命或移动事实。
        constexpr auto allowed=action_tags::invulnerable|action_tags::super_armor;
        if(!rule.priority||rule.priority>1000||(rule.required_tags&rule.blocked_tags)||(rule.granted_tags&~allowed)||
           (parsed==ActionGroup::none&&rule.granted_tags))throw std::runtime_error("动作优先级或标签冲突");
        return rule;
    };
    ActionPolicies p{parse("attack",ActionGroup::body),parse("evade",ActionGroup::body),parse("jump",ActionGroup::none),
        parse("charge",ActionGroup::body),parse("weapon_switch",ActionGroup::equipment),parse("guard",ActionGroup::none),
        parse("sprint",ActionGroup::none),parse("air_jump",ActionGroup::none)};
    if(p.evade.priority<=p.attack.priority||p.evade.priority<=p.charge.priority)throw std::runtime_error("闪避缓存优先级必须大于攻击");
    if(p.charge.granted_tags)throw std::runtime_error("准备阶段不得授予正式攻击效果");
    return p;
}
GroupRules load_group_rules(const std::filesystem::path& path){
    const auto docs=YAML::LoadAllFromFile(path.string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||docs[0]["schema_version"].as<uint32_t>()!=1||
       !docs[0]["body_equipment_exclusive"].as<bool>())throw std::runtime_error("当前动作组必须保持全身与装备互斥");
    return {true};
}
StatusRules load_status_rules(const std::filesystem::path& path){
    const auto docs=YAML::LoadAllFromFile(path.string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=3||docs[0]["schema_version"].as<uint32_t>()!=1)
        throw std::runtime_error("状态效果规则非法");
    return {docs[0]["guard_stun_interrupts"].as<bool>(),docs[0]["hit_stun_pauses"].as<bool>()};
}

}
