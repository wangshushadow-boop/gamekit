#include "nautilus/surface/motion_state.hpp"
// 玩家与 NPC 共享武器动作的独立集成场景，不依赖 Game、Godot 或玩家专属控制器。
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/surface/combat_executor.hpp"
#include "nautilus/ecs/systems/npc_system.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <cmath>
#include "gamekit/character/template_loader.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace ch=gamekit::character;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    ch::CharacterManager characters;
    for(const auto name:{"player","beast"}){
        auto definition=ch::load_template(root/"config/actors/characters"/(std::string(name)+".yaml"));
        CHECK(definition);
        CHECK(characters.register_template(std::move(definition.value))==ch::CharacterError::none);
    }
    SceneEntities entities;
    ActorWorld actors;
    const char* factions[]={"settlers","raiders","settlers","raiders","settlers"};
    for(size_t i=0;i<std::size(factions);++i){
        const auto id=entities.spawn(i==4?EntityKind::monster:EntityKind::npc);
        CHECK(characters.create(id,i==4?"nautilus_beast":"nautilus_player",factions[i])==ch::CharacterError::none);
        CHECK(actors.append(ActorRuntime(id,{i==0?ControllerKind::none:ControllerKind::ai})));
        sync_surface_motion(actors[i]);actors[i].kind=i==4?NAUTILUS_BEAST:NAUTILUS_PLAYER; // 人形测试复用现有模板，不生成新游戏内容
    }
    actors[0].ensure_input();actors[0].ensure_ability();CHECK(actors.acquire(actors[0].id,1,1));
    actors[0].pose=actors[0].spawn.nest=place(20,0,config.radius);
    actors[1].pose=actors[1].spawn.nest=place(0,0,config.radius);
    actors[2].pose=actors[2].spawn.nest=place(0,-1,config.radius);
    actors[3].pose=actors[3].spawn.nest=place(1.8,-1,config.radius);
    actors[4].pose=actors[4].spawn.nest=place(0,-10,config.radius);
    auto& player=actors[0];auto& raider=actors[1];auto& target=actors[2];auto& archer=actors[3];auto& beast=actors[4];
    raider.pose.f=toward(raider.pose.p,target.pose.p);
    InventorySystem inventory(characters,config);inventory.load_templates(root);
    CHECK(inventory.create_actor_bags(player.id,config.bag_count));
    CHECK(inventory.give(player.id,"nautilus_sword",1)==gamekit::inventory::InventoryError::none);
    bool changed=false;CHECK(inventory.equip_definition(player.id,NAUTILUS_GEAR_SWORD,changed)&&changed);
    CHECK(inventory.equip_npc(raider.id,NAUTILUS_GEAR_SWORD+1));
    CHECK(inventory.equip_npc(archer.id,NAUTILUS_GEAR_BOW+1));
    CHECK(inventory.worn_for(raider.id,0)==NAUTILUS_GEAR_SWORD+1);
    CHECK(characters.get_snapshot(raider.id).value.effective_attributes.at("attack")==
          characters.get_snapshot(player.id).value.effective_attributes.at("attack"));
    CHECK(inventory.worn_for(target.id,0)==0);
    SystemScheduler scheduler;Profiler profiler;SceneIndex cells(SphericalSpace{config.radius},scheduler.config().cell_m);
    SpatialSystem spatial(config,scheduler,profiler,cells);
    spatial.rebuild(actors,{},{});spatial.refresh_obstacles({},{},{});
    Planet planet(root,NAUTILUS_FOREST,42,config.radius);
    MovementSystem movement(config,spatial,actors,characters,planet);
    AbilitySystem abilities;abilities.load(root);WeaponSystem weapons;weapons.load(root,abilities);
    CombatSystem rules(42);rules.load_rules(root);
    struct Ports {ActionSystem* actions=nullptr;SurfaceCombatExecutor* battle=nullptr;} ports;
    ActionEffects effects{&ports,
        nullptr,
        [](void*,const ActorCommand&){},[](void*,uint32_t){}};
    ActionSystem actions(config,actors,characters,inventory,weapons,abilities,
        load_action_policies(root/"config/action/policies.yaml"),load_status_rules(root/"config/combat/status_effects.yaml"),effects,surface_spatial_rules(config.radius));
    ports.actions=&actions;
    std::vector<nautilus_resource> resources;std::vector<nautilus_scenery> scenery;const std::vector<nautilus_building> buildings;
    uint64_t tick=1;
    CombatEffects combat_effects{&ports,[](void*,size_t){},
        [](void* u,ActorId source,ActorId target){static_cast<Ports*>(u)->actions->submit_ability({NAUTILUS_PRIMARY_ACTION,target,{},source});},
        [](void*,uint32_t){},[](void*,const nautilus::ActorRuntime&,nautilus::EntityId){}};
    SurfaceCombatExecutor battle(config,actors,characters,inventory,weapons,abilities,spatial,movement,actions,rules,planet,resources,scenery,buildings,tick,combat_effects,entities);
    ports.battle=&battle;
    battle.load_geometry(root);
    actions.set_world_query(battle.world_query());
    // 完整角色回归直接运行正式固定步；单阶段测试也只调用共享阶段实现。
    ActorSimulation simulation;
    const ActorSimulationPorts simulation_ports{movement.simulation_port(),battle.world_query(),battle.effect_port()};
    const auto step_actor=[&](ActorRuntime& actor,double dt){
        CHECK(std::abs(dt-motion_step_s)<1e-9);
        simulation.step(actors,actions,simulation_ports,nullptr,actor.id);
    };
    CHECK(actions.can_attack(raider.id,target.id));
    CHECK(!actions.can_attack(raider.id,archer.id)&&!actions.can_attack(player.id,target.id));
    CHECK(!actions.can_attack(raider.id,raider.id)&&!actions.can_attack(raider.id,UINT64_MAX));
    const auto before=characters.get_snapshot(raider.id).value;
    CHECK(!actions.submit_ability({NAUTILUS_PRIMARY_ACTION,archer.id,{},raider.id}));
    CHECK(characters.get_snapshot(raider.id).value.resources.at("stamina")==before.resources.at("stamina"));
    // 同一个武器模板提供同一个动作定义；没有复制 NPC 动作时序。
    CHECK(actions.entry_attack(raider,false)==actions.entry_attack(player,false));
    // AI 候选由同一动作域生成；查询不扣体力、不修改装备或动作。
    const auto options=actions.ability_options(raider);
    CHECK(options.attacks[0].gear==NAUTILUS_GEAR_SWORD+1&&options.attacks[0].admissible&&options.attacks[1].heavy);
    CHECK(options.guards[1].gear==NAUTILUS_GEAR_SWORD+1&&options.guards[1].admissible);
    CHECK(options.max_range_m==weapons.range(NAUTILUS_GEAR_SWORD+1)&&options.can_evade);
    CHECK(characters.get_snapshot(raider.id).value.resources.at("stamina")==before.resources.at("stamina"));
    CHECK(!actions.ability_options(raider,UINT64_MAX).attacks[0].gear); // 不存在的实例不得成为换装候选
    CHECK(actions.request_ability({raider.id,target.id,InputChannel::primary,AbilityIntent::press,false}));
    CHECK(actions.ability_options(raider).holding);
    CHECK(actions.submit_ability({actor_cancel_ability_command,0,{},raider.id}));
    CHECK(!actions.ability_options(raider).holding&&actions.execution(raider).kind==AbilityKind::none);
    CHECK(characters.get_snapshot(raider.id).value.resources.at("stamina")==before.resources.at("stamina"));
    const auto* definition=actions.entry_attack(raider,false);CHECK(definition);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(player.combat->attack_definition_==definition);
    actions.cancel_attack(player);
    const auto hp=characters.get_snapshot(target.id).value.resources.at("health");
    const auto player_hp=characters.get_snapshot(player.id).value.resources.at("health");
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    CHECK(raider.combat&&raider.combat->attack_definition_==definition&&actions.melee_target_index(raider)==2);
    CHECK(characters.get_snapshot(raider.id).value.resources.at("stamina")==before.resources.at("stamina")-definition->cost("stamina"));
    CHECK(actions.any_attack_active());
    CHECK(actions.execution(raider).kind==AbilityKind::melee&&actions.execution(raider).phase==AbilityPhase::windup);
    step_actor(raider,.02);
    CHECK(characters.get_snapshot(target.id).value.resources.at("health")==hp); // 前摇不能命中
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    CHECK(actors.acquire(raider.id,2,2));
    for(int i=0;i<100&&raider.combat->combo_step_!=2;++i)step_actor(raider,.02);
    CHECK(raider.combat->combo_step_==2);
    CHECK(characters.get_snapshot(target.id).value.resources.at("health")<hp);
    CHECK(target.ai.target_id==raider.id&&target.ai.pursuit.retaliating&&!beast.ai.pursuit.retaliating);
    CHECK(actors.release(raider.id,2,ControllerKind::ai));
    CHECK(characters.get_snapshot(player.id).value.resources.at("health")==player_hp);
    std::array<nautilus_impact,16> impacts{};
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==raider.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(raider);
    // NPC 弓箭从自己所在位置发射，使用自己的装备与体力；箭矢命中允许下标 0 以外的目标。
    archer.pose.f=toward(archer.pose.p,target.pose.p);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},archer.id}));
    const auto old_hp=characters.get_snapshot(target.id).value.resources.at("health");
    for(int i=0;i<100&&!battle.arrow_count();++i)step_actor(archer,.02);
    CHECK(battle.arrow_count()==1&&actions.execution(archer).kind==AbilityKind::projectile);
    nautilus_arrow npc_arrow{};battle.read_arrows({&npc_arrow,1});
    CHECK(cells.find(npc_arrow.id)->layer==Layer::projectile);
    CHECK(dot(archer.combat->action_direction_,npc_arrow.direction)>.999);
    for(int i=0;i<3;++i)step_actor(archer,.02);CHECK(battle.arrow_count()==1); // 同一动作实例只发射一次
    // 箭矢命中时按受击者的位置召集同阵营，追击实际射手。
    CHECK(actors.acquire(archer.id,2,2));
    beast.pose=place(-4,-1,config.radius);spatial.update_actor(actors,beast);
    const auto firing_pose=archer.pose;
    archer.pose=place(6,-1,config.radius);spatial.update_actor(actors,archer);
    const std::array<nautilus_scenery,1> cover{{{place(4,-1,config.radius).p,.7,NAUTILUS_SCENERY_ROCK,0}}};
    spatial.invalidate_obstacles();scenery.assign(cover.begin(),cover.end());spatial.refresh_obstacles(scenery,{},{});
    for(int i=0;i<100&&battle.arrow_count();++i)battle.advance_arrows(.02);
    CHECK(!cells.find(npc_arrow.id));
    CHECK(target.ai.target_id==archer.id&&beast.ai.target_id==archer.id&&beast.behavior.mode==NAUTILUS_CHASE);
    CHECK(target.ai.pursuit.sight.observed_at()==0&&beast.ai.pursuit.sight.observed_at()==0);
    CHECK(spatial.distance(target.ai.pursuit.sight.clue().p,archer.pose.p)>2);
    CHECK(spatial.distance(target.ai.pursuit.sight.clue().p,firing_pose.p)<2);
    CHECK(beast.ai.pursuit.retaliating&&in_enemy_view(beast.pose,beast.ai.pursuit.sight.clue().p));
    spatial.invalidate_obstacles();scenery.clear();spatial.refresh_obstacles(scenery,{},{});
    archer.pose=firing_pose;spatial.update_actor(actors,archer);
    SignificanceSystem significance;
    NpcStep pursuit{actors,characters,config,scheduler,significance,abilities,actions.status_rules(),
        spatial,movement,profiler,{},{},tick,0,0,{}};
    pursuit.effects.user=&actions;
    pursuit.effects.can_attack=[](void* user,ActorId a,ActorId b){return static_cast<ActionSystem*>(user)->can_attack(a,b);};
    const auto initial_gap=spatial.distance(beast.pose.p,archer.pose.p);
    NpcSystem pursuers;
    struct PursuitDriver {NpcSystem& npc;NpcStep& context;} driver{pursuers,pursuit};
    auto pursuit_ports=simulation_ports;pursuit_ports.user=&driver;
    pursuit_ports.collect_lightweight_intents=[](void* u,double dt){auto& d=*static_cast<PursuitDriver*>(u);d.npc.collect_lightweight_intents(d.context,dt);};
    const auto step_pursuit=[&]{simulation.step(actors,actions,pursuit_ports,nullptr,beast.id);};
    for(int i=0;i<5;++i)step_pursuit();
    CHECK(spatial.distance(beast.pose.p,archer.pose.p)<initial_gap-.1);
    CHECK(beast.ai.pursuit.retaliating&&spatial.distance(beast.ai.pursuit.sight.clue().p,archer.pose.p)<.001);
    // 遮挡后移动射手，追击记忆不能跟着墙后的真实位置移动。
    const auto seen=archer.pose;
    const std::array<nautilus_scenery,1> rock{{{place(0,-1,config.radius).p,1.,NAUTILUS_SCENERY_ROCK,0}}};
    spatial.invalidate_obstacles();scenery.assign(rock.begin(),rock.end());spatial.refresh_obstacles(scenery,{},{});
    archer.pose=place(2,-1.5,config.radius);spatial.update_actor(actors,archer);
    ++pursuit.tick;step_pursuit();
    CHECK(beast.ai.pursuit.sight.lost_since()==pursuit.tick&&spatial.distance(beast.ai.pursuit.sight.clue().p,seen.p)<.001);
    spatial.invalidate_obstacles();scenery.clear();spatial.refresh_obstacles(scenery,{},{});
    ++pursuit.tick;step_pursuit();
    CHECK(!beast.ai.pursuit.sight.lost_since()&&spatial.distance(beast.ai.pursuit.sight.clue().p,archer.pose.p)<.001);
    spatial.invalidate_obstacles();scenery.assign(rock.begin(),rock.end());spatial.refresh_obstacles(scenery,{},{});
    ++pursuit.tick;step_pursuit();
    pursuit.tick+=uint64_t(config.enemy_search_duration_s/.02)+1;
    step_pursuit();
    CHECK(beast.ai.target_id==archer.id&&beast.ai.pursuit.sight.lost_since());
    pursuit.tick=*beast.ai.pursuit.started+uint64_t(config.beast_min_chase_duration_s/.02);
    step_pursuit();
    CHECK(beast.behavior.mode==NAUTILUS_RETURN&&!beast.ai.target_id&&!beast.ai.pursuit.sight.target());
    CHECK(beast.ai.last_enemy==archer.id&&std::string_view(beast.ai.disengage_reason)=="失去视线，搜索超时");
    spatial.invalidate_obstacles();scenery.clear();spatial.refresh_obstacles(scenery,{},{});
    archer.pose=seen;spatial.update_actor(actors,archer);
    CHECK(!raider.ai.pursuit.retaliating&&!player.ai.pursuit.retaliating);
    CHECK(actors.release(archer.id,2,ControllerKind::ai));
    actions.clear_actor_actions(target);actions.clear_actor_actions(beast);target.set_mode(NAUTILUS_IDLE);beast.set_mode(NAUTILUS_IDLE);
    CHECK(characters.get_snapshot(target.id).value.resources.at("health")<old_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==archer.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(archer);
    // 自身能力不依赖玩家下标；野兽可以反击敌对 NPC，仍禁止同阵营动物互伤。
    beast.pose=place(0,1,config.radius);spatial.update_actor(actors,beast);
    const auto raider_hp=characters.get_snapshot(raider.id).value.resources.at("health");
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},beast.id}));
    CHECK(beast.presentation_mode()==NAUTILUS_WINDUP&&beast.action.innate_target==raider.id);
    CHECK(actions.execution(beast).kind==AbilityKind::contact_charge&&actions.execution(beast).phase==AbilityPhase::windup);
    const auto before_clock=beast.action.state.body().remaining();timed::apply(beast.reaction.effects,timed::hit_stun,.2);
    step_actor(beast,.02);CHECK(beast.action.state.body().remaining()==before_clock);
    beast.reaction.clear_reactions();step_actor(beast,.02);
    CHECK(std::abs(beast.action.state.body().remaining()-(before_clock-.02))<1e-9); // 一步只能推进一次时钟
    for(int i=0;i<100&&beast.presentation_mode()!=NAUTILUS_RECOVER;++i){step_actor(beast,.02);}
    CHECK(characters.get_snapshot(raider.id).value.resources.at("health")<raider_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==beast.id&&impacts[0].target_id==raider.id);
    // 完整动作一致性：同一个输入控制器、时间线、蓄力、格挡、闪避和换装。
    for(auto* actor:{&player,&raider}){
        actor->ensure_input();actor->ensure_ability();actions.clear_actor_actions(*actor);actor->reaction.clear_reactions();
        *actor->control={};*actor->combat={};reset_surface_motion(*actor);actor->jump_motion={};actor->action.stance_=NAUTILUS_WALK;
        const auto stats=characters.get_snapshot(actor->id).value;
        CHECK(characters.apply_resource_delta(actor->id,"stamina",stats.effective_attributes.at("max_stamina")-stats.resources.at("stamina")));
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_ATTACK_PRESS,UINT64_MAX)==NAUTILUS_OK);
    }
    for(int i=0;i<60;++i)for(auto* actor:{&player,&raider}){
        actions.tick_actor_status(*actor,.02);actions.process_action_requests(*actor,.02);
        ActorSimulation::advance_weapon(*actor,actions,simulation_ports.world,simulation_ports.effects,false);
    }
    const auto p_charge=actions.attack_state(player),n_charge=actions.attack_state(raider);
    CHECK(p_charge.stage==NAUTILUS_ATTACK_CHARGE&&n_charge.stage==p_charge.stage&&n_charge.heavy&&p_charge.heavy);
    CHECK(n_charge.attack_charge_phase==p_charge.attack_charge_phase&&n_charge.attack_prepare_fraction==p_charge.attack_prepare_fraction);
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_ATTACK_RELEASE,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);ActorSimulation::advance_weapon(*actor,actions,simulation_ports.world,simulation_ports.effects,false);
    }
    CHECK(player.combat->attack_definition_==raider.combat->attack_definition_&&raider.combat->attack_heavy_);
    CHECK(characters.get_snapshot(player.id).value.resources.at("stamina")==characters.get_snapshot(raider.id).value.resources.at("stamina"));
    actions.cancel_attack(player);actions.cancel_attack(raider);
    // 同一件剑同时提供攻击和防御，不依赖另一只手的盾牌。
    CHECK(actions.guard_gear(player)==NAUTILUS_GEAR_SWORD+1&&actions.guard_gear(raider)==NAUTILUS_GEAR_SWORD+1);
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,NAUTILUS_INPUT_SECONDARY,0,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);
        CHECK(actor->action.stance_==NAUTILUS_GUARD&&actions.guard_active(*actor));
    }
    CHECK(player.combat->sustained.age_s==raider.combat->sustained.age_s);
    CHECK(!actions.perfect_guard(raider)); // AI 只能普通格挡
    CHECK(actors.acquire(raider.id,2,2)); // 同一角色由第二名玩家控制后共享完美格挡
    for(auto* actor:{&player,&raider}){
        CHECK(actions.execution(*actor).kind==AbilityKind::guard&&actions.execution(*actor).phase==AbilityPhase::sustained);
        CHECK(actions.perfect_guard(*actor));actions.consume_guard(*actor,true,1.);
        CHECK(!actions.perfect_guard(*actor));
        ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);CHECK(!actions.perfect_guard(*actor));
    }
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_STEP_EVADE,0)==NAUTILUS_OK);
        ActorInputController::set_motion(*actor,{},actor->pose.f,NAUTILUS_STEP_EVADE);
        actions.process_action_requests(*actor,.02);ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);
        CHECK(actor->action.stance_==NAUTILUS_STEP_DODGE);
        CHECK(actions.actor_tags(*actor)&action_tags::invulnerable);
    }
    CHECK(actions.dodge_elapsed(player)==actions.dodge_elapsed(raider));
    CHECK(characters.get_snapshot(player.id).value.resources.at("stamina")==characters.get_snapshot(raider.id).value.resources.at("stamina"));
    for(auto* actor:{&player,&raider}){
        actions.clear_actor_actions(*actor);*actor->control={};actor->action.stance_=NAUTILUS_WALK;
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_JUMP,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);
        CHECK(surface_height(*actor)>0);
    }
    CHECK(surface_height(player)==surface_height(raider)&&surface_vertical_speed(player)==surface_vertical_speed(raider));
    for(auto* actor:{&player,&raider}){reset_surface_motion(*actor);actor->jump_motion={};actions.clear_actor_actions(*actor);*actor->control={};}
    CHECK(inventory.give(player.id,"nautilus_bow",1)==gamekit::inventory::InventoryError::none);
    const auto p_bow=inventory.first_owned_gear_for(player.id,NAUTILUS_GEAR_BOW+1);
    const auto n_bow=inventory.grant_npc_item(raider.id,NAUTILUS_GEAR_BOW+1);
    const auto p_sword=inventory.worn_item_for(player.id,0),n_sword=inventory.worn_item_for(raider.id,0);
    CHECK(p_bow&&n_bow&&!actions.request_switch(player,n_bow)&&!actions.request_switch(raider,p_bow));
    // 真实备用实例的预览只计算替换后绑定，不能改变库存或装备。
    NpcSystem tactics;tactics.load_rules(root);
    const auto current=actions.ability_options(raider),preview=actions.ability_options(raider,n_bow);
    CHECK(current.attacks[0].gear==NAUTILUS_GEAR_SWORD+1&&preview.attacks[0].gear==NAUTILUS_GEAR_BOW+1);
    CHECK(preview.attacks[0].item==n_bow&&!preview.guards[1].gear);
    CHECK(inventory.worn_item_for(raider.id,0)==n_sword);
    CHECK(tactics.choose_attack(preview,15,false)->score>tactics.choose_attack(current,15,false)->score+tactics.combat_tactics().switch_margin);
    CHECK(tactics.choose_attack(current,1,false)->score>tactics.choose_attack(preview,1,false)->score+tactics.combat_tactics().switch_margin);
    CHECK(actions.request_switch(player,p_bow)&&actions.request_switch(raider,n_bow));
    for(int i=0;i<50;++i){
        actions.update_switch(player,.02);actions.update_switch(raider,.02);
        CHECK(actions.switch_phase(player)==actions.switch_phase(raider));
        CHECK(inventory.worn_for(player.id,0)==inventory.worn_for(raider.id,0));
    }
    CHECK(inventory.worn_item_for(player.id,0)==p_bow&&inventory.worn_item_for(raider.id,0)==n_bow);
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,NAUTILUS_INPUT_SECONDARY,0,0)==NAUTILUS_OK);
        ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);CHECK(actions.execution(*actor).kind==AbilityKind::aim);
        CHECK(ActorInputController::submit(*actor,0,0,0,0,0)==NAUTILUS_OK);
        ActorSimulation::advance_motion(*actor,actions,simulation_ports.motion,simulation_ports.world);CHECK(actions.execution(*actor).kind==AbilityKind::none);
    }
    CHECK(actions.request_switch(player,p_sword)&&actions.request_switch(raider,n_sword));
    for(int i=0;i<50;++i){actions.update_switch(player,.02);actions.update_switch(raider,.02);}
    CHECK(inventory.worn_item_for(player.id,0)==p_sword&&inventory.worn_item_for(raider.id,0)==n_sword);
    player.pose=place(0,0,config.radius);raider.pose=place(0,-1,config.radius);
    player.pose.f=toward(player.pose.p,raider.pose.p);raider.pose.f=toward(raider.pose.p,player.pose.p);
    spatial.update_actor(actors,player);spatial.update_actor(actors,raider);
    const auto before_player=characters.get_snapshot(player.id).value.resources.at("health"),before_npc=characters.get_snapshot(raider.id).value.resources.at("health");
    // 统一生产协议：仅提供骨骼挂点，玩家与 NPC 的空挥与防御都由 C++ 公共几何计算。
    struct PoseProbe{ActorId player,npc;unsigned player_calls=0,npc_calls=0,shield_calls=0,sword_guard_calls=0;bool miss=true;} pose_probe{player.id,raider.id};
    battle.set_pose_sampler([](void* u,const nautilus_pose_sample_request* q,nautilus_socket_frame* out)->int32_t{
        auto& p=*static_cast<PoseProbe*>(u);
        if(q->actor_id==p.player)++p.player_calls;else if(q->actor_id==p.npc)++p.npc_calls;else return -1;
        const auto up=scale(q->origin,1/std::sqrt(dot(q->origin,q->origin)));
        const auto f=q->forward;const Vec3 right{f.y*up.z-f.z*up.y,f.z*up.x-f.x*up.z,f.x*up.y-f.y*up.x};
        if(std::string_view(q->animation)=="sword_block"){
            // 同一盒中心位置，不同装备挂点与局部尺寸；确认主手采样不是盾牌挂点。
            const bool sword=q->gear==NAUTILUS_GEAR_SWORD+1;
            if(sword){if(q->socket!=0)return -1;++p.sword_guard_calls;}
            else{if(q->gear!=NAUTILUS_GEAR_SHIELD+1||q->socket!=1)return -1;++p.shield_calls;}
            *out={add(add(q->origin,scale(up,sword?.26:.8)),scale(f,.72)),right,up,f};
        }else{
            *out={add(q->origin,scale(up,p.miss?4.:.8)),right,f,up};
        }
        return q->kind==NAUTILUS_PLAYER&&q->phase>=0&&q->phase<=1?0:-1;
    },&pose_probe);
    for(auto* actor:{&player,&raider}){
        actions.clear_actor_actions(*actor);actor->reaction.clear_reactions();*actor->control={};
        actor->action.stance_=NAUTILUS_WALK;
        const auto stats=characters.get_snapshot(actor->id).value;
        CHECK(characters.apply_resource_delta(actor->id,"stamina",stats.effective_attributes.at("max_stamina")-stats.resources.at("stamina")));
    }
    // 其他角色移出测试区域，固定相同输入和站位只改变控制者身份。
    for(auto* actor:{&target,&archer,&beast}){actor->pose=place(30,30,config.radius);spatial.update_actor(actors,*actor);}
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,player.id,{},raider.id}));
    for(int i=0;i<60;++i)for(auto* actor:{&player,&raider}){ActorSimulation::advance_weapon(*actor,actions,simulation_ports.world,simulation_ports.effects,false);actions.finish_ability(*actor);}
    CHECK(pose_probe.player_calls>0&&pose_probe.player_calls==pose_probe.npc_calls);
    CHECK(characters.get_snapshot(player.id).value.resources.at("health")==before_player&&characters.get_snapshot(raider.id).value.resources.at("health")==before_npc);
    // 剑与盾牌均通过同一碰撞执行器；分别验证玩家/NPC 使用主手与副手格挡。
    pose_probe.miss=false;
    for(bool with_shield:{false,true}){
        if(with_shield){
            CHECK(inventory.give(player.id,"nautilus_shield",1)==gamekit::inventory::InventoryError::none);
            CHECK(inventory.equip_definition(player.id,NAUTILUS_GEAR_SHIELD,changed)&&changed);
            CHECK(inventory.equip_npc(raider.id,NAUTILUS_GEAR_SHIELD+1));
            CHECK(actions.guard_gear(player)==NAUTILUS_GEAR_SHIELD+1&&actions.guard_gear(raider)==NAUTILUS_GEAR_SHIELD+1);
        }
    for(auto* source:{&player,&raider}){
        auto& defender=source==&player?raider:player;
        actions.clear_actor_actions(*source);actions.clear_actor_actions(defender);
        source->reaction.clear_reactions();defender.reaction.clear_reactions();*source->control={};*defender.control={};
        source->action.stance_=NAUTILUS_WALK;defender.action.stance_=NAUTILUS_WALK;
        const auto defense=characters.get_snapshot(defender.id).value;
        CHECK(characters.apply_resource_delta(defender.id,"stamina",defense.effective_attributes.at("max_stamina")-defense.resources.at("stamina")));
        CHECK(ActorInputController::submit(defender,0,0,NAUTILUS_INPUT_SECONDARY,0,0)==NAUTILUS_OK);
        actions.stop_sustained(defender);
        ActorSimulation::advance_motion(defender,actions,simulation_ports.motion,simulation_ports.world);
        CHECK(defender.action.stance_==NAUTILUS_GUARD);
        const auto hp=characters.get_snapshot(defender.id).value.resources.at("health");
        const auto stats=characters.get_snapshot(source->id).value;
        CHECK(characters.apply_resource_delta(source->id,"stamina",stats.effective_attributes.at("max_stamina")-stats.resources.at("stamina")));
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,defender.id,{},source->id}));
        for(int i=0;i<60&&actions.attack_remaining(*source)>0;++i){ActorSimulation::advance_weapon(*source,actions,simulation_ports.world,simulation_ports.effects,false);actions.finish_ability(*source);}
        CHECK(characters.get_snapshot(defender.id).value.resources.at("health")==hp);
        CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==source->id&&impacts[0].target_id==defender.id);
        CHECK((impacts[0].flags&NAUTILUS_IMPACT_PERFECT_GUARD)!=0);
    }
    }
    CHECK(pose_probe.shield_calls>0&&pose_probe.sword_guard_calls==0);
    // 在种子地形上选一段一米内有明显高差的坡，让两种控制者互换上下坡。
    bool found_slope=false;
    for(int x=-100;x<100&&!found_slope;x+=2)for(int z=-100;z<100&&!found_slope;z+=2){
        auto low=place(x,z,config.radius),high=place(x+1,z,config.radius);
        if(planet.height(high.p)-planet.height(low.p)<.25)continue;
        player.pose=low;raider.pose=high;found_slope=true;
    }
    CHECK(found_slope);
    for(auto* actor:{&player,&raider})spatial.update_actor(actors,*actor);
    for(auto* source:{&player,&raider}){
        auto& defender=source==&player?raider:player;
        actions.clear_actor_actions(*source);actions.clear_actor_actions(defender);
        source->reaction.clear_reactions();defender.reaction.clear_reactions();*source->control={};*defender.control={};
        source->action.stance_=defender.action.stance_=NAUTILUS_WALK;
        source->pose.f=toward(source->pose.p,defender.pose.p);
        const auto stats=characters.get_snapshot(source->id).value;
        CHECK(characters.apply_resource_delta(source->id,"stamina",stats.effective_attributes.at("max_stamina")-stats.resources.at("stamina")));
        const double sign=source==&player?1.:-1.;
        // 合成剑刃沿动作方向出手，接触仍由实际扫掠算法求交。
        battle.set_pose_sampler([](void*,const nautilus_pose_sample_request* q,nautilus_socket_frame* out)->int32_t{
            const auto up=scale(q->origin,1/std::sqrt(dot(q->origin,q->origin)));
            const auto dir=q->action_direction;
            if(!valid_unit(dir))return -1;
            const auto cross=[](Vec3 a,Vec3 b)->Vec3{return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
            const auto side=cross(dir,up);
            const auto right=scale(side,1/std::sqrt(dot(side,side)));
            *out={add(add(q->origin,scale(up,.825)),scale(dir,.35)),right,dir,cross(right,dir)};
            return 0;
        },nullptr);
        const auto hp=characters.get_snapshot(defender.id).value.resources.at("health");
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,defender.id,{},source->id}));
        ActorSimulation::advance_weapon(*source,actions,simulation_ports.world,simulation_ports.effects,false);
        CHECK(sign*dot(source->combat->action_direction_,source->pose.p)>.15);
        for(int n=0;n<60&&actions.attack_remaining(*source)>0;++n){ActorSimulation::advance_weapon(*source,actions,simulation_ports.world,simulation_ports.effects,false);actions.finish_ability(*source);}
        CHECK(characters.get_snapshot(defender.id).value.resources.at("health")<hp);
    }
    // 暂停与换装取消必须按角色实例作用，不得隐式清空玩家的请求。
    player.action.pending_item=123;raider.action.pending_item=456;
    player.control->walk_=1;raider.control->walk_=-1;
    actions.pause(raider);
    CHECK(raider.action.pending_item==0&&raider.control->walk_==0);
    CHECK(player.action.pending_item==123&&player.control->walk_==1);
    actions.pause(player);
    CHECK(player.action.pending_item==0&&player.control->walk_==0);
    // 人形追击者只能通过同伴目击更新被遮挡目标的线索，离线立即丢弃。
    target.ensure_input();target.ensure_ability();target.set_mode(NAUTILUS_IDLE);
    target.pose=place(-2,-1,config.radius);
    raider.pose=place(2,-1,config.radius);
    target.pose.f=toward(target.pose.p,raider.pose.p);
    beast.pose=beast.spawn.nest=place(2,1,config.radius);
    beast.pose.f=toward(beast.pose.p,raider.pose.p);
    actions.clear_actor_actions(beast);beast.reaction.clear_reactions();beast.set_mode(NAUTILUS_CHASE);beast.ai.target_id=raider.id;
    target.ai.target_id=raider.id;
    spatial.rebuild(actors,{},{});
    pursuit.effects.ability_options=[](void*,const ActorRuntime&,uint64_t){return AbilityOptions{};};
    pursuers.load_rules(root);
    pursuers.collect_weapon_intents(pursuit);
    CHECK(target.ai.pursuit.sight.target()==raider.id);
    spatial.invalidate_obstacles();scenery.assign(rock.begin(),rock.end());spatial.refresh_obstacles(scenery,{},{});
    raider.pose=place(2,-2,config.radius);spatial.update_actor(actors,raider);
    ++pursuit.tick;step_pursuit();pursuers.collect_weapon_intents(pursuit);
    CHECK(target.ai.pursuit.sight.lost_since()==pursuit.tick&&target.ai.pursuit.sight.observed_at()==pursuit.tick);
    CHECK(spatial.distance(target.ai.pursuit.sight.clue().p,raider.pose.p)<.001);
    CHECK(actors.release(raider.id,2,ControllerKind::none));
    ++pursuit.tick;pursuers.collect_weapon_intents(pursuit);
    CHECK(raider.present());
    CHECK(actors.acquire(raider.id,2,2));
    // 人形主动发现后，时间和距离必须同时达标才能因距离脱战。
    spatial.invalidate_obstacles();scenery.clear();spatial.refresh_obstacles(scenery,{},{});
    target.set_mode(NAUTILUS_IDLE);target.ai.goal_valid=false;
    raider.pose=place(-1,-1,config.radius);spatial.update_actor(actors,raider);
    target.pose.f=toward(target.pose.p,raider.pose.p);
    pursuers.collect_weapon_intents(pursuit);
    CHECK(target.ai.target_id==raider.id&&target.ai.pursuit.started);
    const auto move_raider=[&](double gap){
        raider.pose=target.pose;advance(raider.pose,gap/config.radius);
        spatial.update_actor(actors,raider);
        pursuers.collect_weapon_intents(pursuit);
    };
    pursuit.tick=*target.ai.pursuit.started+uint64_t(pursuers.combat_tactics().min_chase_duration_s/.02)-1;
    move_raider(21);CHECK(target.ai.target_id==raider.id);
    ++pursuit.tick;
    move_raider(19);CHECK(target.ai.target_id==raider.id);
    move_raider(20);CHECK(target.ai.target_id==raider.id);
    move_raider(21);CHECK(target.ai.target_id!=raider.id&&target.ai.last_enemy==raider.id);
    // 销毁装备绑定前必须卸下；释放后玩家库存与属性不受影响。
    const auto old_id=archer.id;
    inventory.release_actor(old_id);CHECK(inventory.worn_for(old_id,0)==0);
    CHECK(characters.destroy(old_id)==ch::CharacterError::none);
    entities.retire(old_id,EntityKind::npc);
    spatial.remove_actor(old_id);
    const auto replacement=entities.spawn(EntityKind::npc);
    CHECK(characters.create(replacement,"nautilus_player","raiders")==ch::CharacterError::none);
    CHECK(actors.replace(3,ActorRuntime(replacement,{ControllerKind::ai})));
    spatial.register_actor(actors[3],3);
    CHECK(!actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},old_id}));
    CHECK(inventory.worn_for(player.id,0)==NAUTILUS_GEAR_SWORD+1);
    return 0;
}
