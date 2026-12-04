// 玩家与 NPC 共享武器动作的独立集成场景，不依赖 Game、Godot 或玩家专属控制器。
#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/systems/npc_system.hpp"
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
        auto definition=ch::load_template(root/"templates/character"/(std::string(name)+".yaml"));
        CHECK(definition);
        CHECK(characters.register_template(std::move(definition.value))==ch::CharacterError::none);
    }
    ActorRegistry actors(5);
    const char* factions[]={"settlers","raiders","settlers","raiders","wildlife"};
    for(size_t i=0;i<actors.size();++i){
        const auto id=characters.create(i==4?"nautilus_beast":"nautilus_player",factions[i]);
        CHECK(id);actors.assign_id(i,id.value);
        actors[i].kind=i==4?NAUTILUS_BEAST:NAUTILUS_PLAYER; // 人形测试复用现有模板，不生成新游戏内容
    }
    actors[0].pose=actors[0].nest=place(20,0,config.radius);
    actors[1].pose=actors[1].nest=place(0,0,config.radius);
    actors[2].pose=actors[2].nest=place(0,-1,config.radius);
    actors[3].pose=actors[3].nest=place(1.8,-1,config.radius);
    actors[4].pose=actors[4].nest=place(0,-10,config.radius);
    auto& player=actors[0];auto& raider=actors[1];auto& target=actors[2];auto& archer=actors[3];auto& beast=actors[4];
    raider.pose.f=toward(raider.pose.p,target.pose.p);
    InventorySystem inventory(characters,config);inventory.load_templates(root);
    inventory.create_player_bags();inventory.attach(player.id);
    CHECK(inventory.add_player("nautilus_sword",1)==gamekit::inventory::InventoryError::none);
    bool changed=false;CHECK(inventory.equip_definition(player.id,NAUTILUS_GEAR_SWORD,changed)&&changed);
    CHECK(inventory.equip_npc(raider.id,NAUTILUS_GEAR_SWORD+1));
    CHECK(inventory.equip_npc(archer.id,NAUTILUS_GEAR_BOW+1));
    CHECK(inventory.worn_for(raider.id,0)==NAUTILUS_GEAR_SWORD+1);
    CHECK(characters.get_snapshot(raider.id).value.effective_attributes.attack==
          characters.get_snapshot(player.id).value.effective_attributes.attack);
    CHECK(inventory.worn_for(target.id,0)==0);
    SystemScheduler scheduler;Profiler profiler;SpatialSystem spatial(config,scheduler,profiler);
    spatial.rebuild(actors,{},{});spatial.refresh_obstacles({},{},{});
    Planet planet(root,NAUTILUS_FOREST,42,config.radius);
    MovementSystem movement(config,spatial,actors,characters,planet);
    AbilitySystem abilities;abilities.load(root);WeaponSystem weapons;weapons.load(root,abilities);
    CombatSystem rules(42);rules.load_rules(root);
    struct Ports {ActionSystem* actions=nullptr;CombatExecutor* battle=nullptr;} ports;
    ActionEffects effects{&ports,
        [](void* u,const AbilityEffect& effect){static_cast<Ports*>(u)->battle->execute_effect(effect);},
        [](void*,const ActorCommand&){},[](void*,uint32_t){},[](void*){}};
    ActionSystem actions(config,actors,characters,inventory,weapons,abilities,spatial,rules,
        load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),effects);
    ports.actions=&actions;
    std::vector<nautilus_resource> resources;const std::vector<nautilus_scenery> scenery;const std::vector<nautilus_building> buildings;
    uint64_t tick=1;
    CombatEffects combat_effects{&ports,[](void*,size_t){},
        [](void* u,ActorId source,ActorId target){static_cast<Ports*>(u)->actions->submit_ability({NAUTILUS_PRIMARY_ACTION,target,{},source});},
        [](void*,uint32_t){},[](void*,const nautilus_resource&){return false;},[](void*,size_t){}};
    CombatExecutor battle(config,actors,characters,inventory,weapons,abilities,spatial,movement,actions,rules,planet,resources,scenery,buildings,tick,combat_effects);
    ports.battle=&battle;
    // 独立集成测试复用与 Game 相同的固定步阶段，不再维护 NPC 专用推进函数。
    const auto step_actor=[&](ActorRuntime& actor,double dt){
        actions.tick_actor_status(actor,dt);actions.process_action_requests(actor,dt);actions.update_switch(actor,dt);
        const auto speed=movement.update_actor(actor,dt,actions,actions.has_projectile(actions.movement_attack_gear(actor)));
        battle.advance_ability(actor,dt,speed);actions.finish_ability(actor);
    };
    CHECK(actions.can_attack(raider.id,target.id));
    CHECK(!actions.can_attack(raider.id,archer.id)&&!actions.can_attack(player.id,target.id));
    CHECK(!actions.can_attack(raider.id,raider.id)&&!actions.can_attack(raider.id,UINT64_MAX));
    const auto before=characters.get_snapshot(raider.id).value;
    CHECK(!actions.submit_ability({NAUTILUS_PRIMARY_ACTION,archer.id,{},raider.id}));
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina);
    // 同一个武器模板提供同一个动作定义；没有复制 NPC 动作时序。
    CHECK(actions.entry_attack(raider,false)==actions.entry_attack(player,false));
    // AI 候选由同一动作域生成；查询不扣体力、不修改装备或动作。
    const auto options=actions.ability_options(raider);
    CHECK(options.attacks[0].gear==NAUTILUS_GEAR_SWORD+1&&options.attacks[0].admissible&&options.attacks[1].heavy);
    CHECK(options.guards[1].gear==NAUTILUS_GEAR_SWORD+1&&options.guards[1].admissible);
    CHECK(options.max_range_m==weapons.range(NAUTILUS_GEAR_SWORD+1)&&options.can_evade);
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina);
    CHECK(!actions.ability_options(raider,UINT64_MAX).attacks[0].gear); // 不存在的实例不得成为换装候选
    CHECK(actions.request_ability({raider.id,target.id,InputChannel::primary,AbilityIntent::press,false}));
    CHECK(actions.ability_options(raider).holding);
    CHECK(actions.submit_ability({actor_cancel_ability_command,0,{},raider.id}));
    CHECK(!actions.ability_options(raider).holding&&actions.execution(raider).kind==AbilityKind::none);
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina);
    const auto* definition=actions.entry_attack(raider,false);CHECK(definition);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(player.combat->attack_definition_==definition);
    actions.cancel_attack(player);
    const auto hp=characters.get_snapshot(target.id).value.health;
    const auto player_hp=characters.get_snapshot(player.id).value.health;
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    CHECK(raider.combat&&raider.combat->attack_definition_==definition&&actions.melee_target_index(raider)==2);
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina-definition->stamina_cost);
    CHECK(actions.any_attack_active());
    CHECK(actions.execution(raider).kind==AbilityKind::melee&&actions.execution(raider).phase==AbilityPhase::windup);
    step_actor(raider,.02);
    CHECK(characters.get_snapshot(target.id).value.health==hp); // 前摇不能命中
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    for(int i=0;i<100&&raider.combat->combo_step_!=2;++i)step_actor(raider,.02);
    CHECK(raider.combat->combo_step_==2);
    CHECK(characters.get_snapshot(target.id).value.health<hp);
    CHECK(characters.get_snapshot(player.id).value.health==player_hp);
    std::array<nautilus_impact,16> impacts{};
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==raider.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(raider);
    // NPC 弓箭从自己所在位置发射，使用自己的装备与体力；箭矢命中允许下标 0 以外的目标。
    archer.pose.f=toward(archer.pose.p,target.pose.p);
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},archer.id}));
    const auto old_hp=characters.get_snapshot(target.id).value.health;
    for(int i=0;i<100&&!battle.arrow_count();++i)step_actor(archer,.02);
    CHECK(battle.arrow_count()==1&&actions.execution(archer).kind==AbilityKind::projectile);
    battle.execute_effect({AbilityEffectKind::launch_projectile,archer.id,target.id,1.});
    for(int i=0;i<3;++i)step_actor(archer,.02);CHECK(battle.arrow_count()==1); // 重复效果与固定步都不能再次发射
    for(int i=0;i<100&&battle.arrow_count();++i)battle.advance_arrows(.02);
    CHECK(characters.get_snapshot(target.id).value.health<old_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==archer.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(archer);
    // 自身能力不依赖玩家下标；野兽可以反击敌对 NPC，仍禁止同阵营动物互伤。
    beast.pose=place(0,1,config.radius);spatial.update_actor(actors,beast);
    const auto raider_hp=characters.get_snapshot(raider.id).value.health;
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},beast.id}));
    CHECK(beast.mode==NAUTILUS_WINDUP&&beast.target_id==raider.id);
    CHECK(actions.execution(beast).kind==AbilityKind::contact_charge&&actions.execution(beast).phase==AbilityPhase::windup);
    const auto before_clock=beast.mode_remaining();beast.status.hit_stun=.2;
    battle.advance_ability(beast,.02);CHECK(beast.mode_remaining()==before_clock);
    beast.status.clear();battle.advance_ability(beast,.02);
    CHECK(std::abs(beast.mode_remaining()-(before_clock-.02))<1e-9); // 一步只能推进一次时钟
    for(int i=0;i<100&&beast.mode!=NAUTILUS_RECOVER;++i){battle.advance_ability(beast,.02);}
    CHECK(characters.get_snapshot(raider.id).value.health<raider_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==beast.id&&impacts[0].target_id==raider.id);
    // 完整动作一致性：同一个输入控制器、时间线、蓄力、格挡、闪避和换装。
    for(auto* actor:{&player,&raider}){
        actor->enable_weapon_control();actions.clear_actor_actions(*actor);actor->status.clear();
        *actor->control={};*actor->combat={};actor->height_=actor->vertical_speed_=0;actor->stance_=NAUTILUS_WALK;
        const auto stats=characters.get_snapshot(actor->id).value;
        CHECK(characters.apply_stamina_delta(actor->id,stats.effective_attributes.max_stamina-stats.stamina));
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_ATTACK_PRESS,UINT64_MAX)==NAUTILUS_OK);
    }
    for(int i=0;i<60;++i)for(auto* actor:{&player,&raider}){
        actions.tick_actor_status(*actor,.02);actions.process_action_requests(*actor,.02);
        battle.advance_ability(*actor,.02,0);
    }
    const auto p_charge=actions.attack_state(player),n_charge=actions.attack_state(raider);
    CHECK(p_charge.stage==NAUTILUS_ATTACK_CHARGE&&n_charge.stage==p_charge.stage&&n_charge.heavy&&p_charge.heavy);
    CHECK(n_charge.attack_charge_phase==p_charge.attack_charge_phase&&n_charge.attack_prepare_fraction==p_charge.attack_prepare_fraction);
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_ATTACK_RELEASE,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);battle.advance_ability(*actor,.02,0);
    }
    CHECK(player.combat->attack_definition_==raider.combat->attack_definition_&&raider.combat->attack_heavy_);
    CHECK(characters.get_snapshot(player.id).value.stamina==characters.get_snapshot(raider.id).value.stamina);
    actions.cancel_attack(player);actions.cancel_attack(raider);
    // 同一件剑同时提供攻击和防御，不依赖另一只手的盾牌。
    CHECK(actions.guard_gear(player)==NAUTILUS_GEAR_SWORD+1&&actions.guard_gear(raider)==NAUTILUS_GEAR_SWORD+1);
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,NAUTILUS_INPUT_SECONDARY,0,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);movement.update_actor(*actor,.02,actions,false);
        CHECK(actor->stance_==NAUTILUS_GUARD&&actions.guard_active(*actor));
    }
    CHECK(player.combat->sustained.age_s==raider.combat->sustained.age_s);
    for(auto* actor:{&player,&raider}){
        CHECK(actions.execution(*actor).kind==AbilityKind::guard&&actions.execution(*actor).phase==AbilityPhase::sustained);
        CHECK(actions.perfect_guard(*actor));actions.consume_guard(*actor,true,1.);
        CHECK(!actions.perfect_guard(*actor));
        movement.update_actor(*actor,.02,actions,false);CHECK(!actions.perfect_guard(*actor));
    }
    for(auto* actor:{&player,&raider}){
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_STEP_EVADE,0)==NAUTILUS_OK);
        ActorInputController::set_motion(*actor,{},actor->pose.f,NAUTILUS_STEP_EVADE);
        actions.process_action_requests(*actor,.02);movement.update_actor(*actor,.02,actions,false);
        CHECK(actor->stance_==NAUTILUS_STEP_DODGE);
        CHECK(actions.actor_tags(*actor)&action_tags::invulnerable);
    }
    CHECK(actions.dodge_elapsed(player)==actions.dodge_elapsed(raider));
    CHECK(characters.get_snapshot(player.id).value.stamina==characters.get_snapshot(raider.id).value.stamina);
    for(auto* actor:{&player,&raider}){
        actions.clear_actor_actions(*actor);*actor->control={};actor->stance_=NAUTILUS_WALK;
        CHECK(ActorInputController::submit(*actor,0,0,0,NAUTILUS_JUMP,0)==NAUTILUS_OK);
        actions.process_action_requests(*actor,.02);movement.update_actor(*actor,.02,actions,false);
        CHECK(actor->height_>0);
    }
    CHECK(player.height_==raider.height_&&player.vertical_speed_==raider.vertical_speed_);
    for(auto* actor:{&player,&raider}){actor->height_=actor->vertical_speed_=0;actions.clear_actor_actions(*actor);*actor->control={};}
    CHECK(inventory.add_player("nautilus_bow",1)==gamekit::inventory::InventoryError::none);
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
        movement.update_actor(*actor,.02,actions,true);CHECK(actions.execution(*actor).kind==AbilityKind::aim);
        CHECK(ActorInputController::submit(*actor,0,0,0,0,0)==NAUTILUS_OK);
        movement.update_actor(*actor,.02,actions,true);CHECK(actions.execution(*actor).kind==AbilityKind::none);
    }
    CHECK(actions.request_switch(player,p_sword)&&actions.request_switch(raider,n_sword));
    for(int i=0;i<50;++i){actions.update_switch(player,.02);actions.update_switch(raider,.02);}
    CHECK(inventory.worn_item_for(player.id,0)==p_sword&&inventory.worn_item_for(raider.id,0)==n_sword);
    // 同一几何提供者必须收到两个不同的攻击者 ID。返回空接触，两者都不得退回数值命中。
    struct SweepProbe{ActorId a,b;unsigned a_calls=0,b_calls=0;} probe{player.id,raider.id};
    battle.set_weapon_sweep([](void* u,const nautilus_sweep_request* q,const nautilus_sweep_candidate*,uint32_t,nautilus_sweep_contact*)->int32_t{
        auto& s=*static_cast<SweepProbe*>(u);
        if(q->actor_id==s.a)++s.a_calls;else if(q->actor_id==s.b)++s.b_calls;else return -1;
        return q->actor_kind==NAUTILUS_PLAYER?0:-1;
    },&probe);
    player.pose=place(0,0,config.radius);raider.pose=place(0,-1,config.radius);
    player.pose.f=toward(player.pose.p,raider.pose.p);raider.pose.f=toward(raider.pose.p,player.pose.p);
    spatial.update_actor(actors,player);spatial.update_actor(actors,raider);
    const auto before_player=characters.get_snapshot(player.id).value.health,before_npc=characters.get_snapshot(raider.id).value.health;
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,player.id,{},raider.id}));
    for(int i=0;i<60;++i)for(auto* actor:{&player,&raider}){battle.advance_ability(*actor,.02,0);actions.finish_ability(*actor);}
    CHECK(probe.a_calls>0&&probe.b_calls>0&&probe.a_calls==probe.b_calls);
    CHECK(characters.get_snapshot(player.id).value.health==before_player&&characters.get_snapshot(raider.id).value.health==before_npc);
    // 真实新协议：只提供骨骼挂点（不返回是否命中），命中由公共 C++ 几何计算。
    battle.load_geometry(root);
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
        actions.clear_actor_actions(*actor);actor->status.clear();*actor->control={};
        actor->stance_=NAUTILUS_WALK;
        const auto stats=characters.get_snapshot(actor->id).value;
        CHECK(characters.apply_stamina_delta(actor->id,stats.effective_attributes.max_stamina-stats.stamina));
    }
    // 其他角色移出测试区域，固定相同输入和站位只改变控制者身份。
    for(auto* actor:{&target,&archer,&beast}){actor->pose=place(30,30,config.radius);spatial.update_actor(actors,*actor);}
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,player.id,{},raider.id}));
    for(int i=0;i<60;++i)for(auto* actor:{&player,&raider}){battle.advance_ability(*actor,.02,0);actions.finish_ability(*actor);}
    CHECK(pose_probe.player_calls>0&&pose_probe.player_calls==pose_probe.npc_calls);
    CHECK(characters.get_snapshot(player.id).value.health==before_player&&characters.get_snapshot(raider.id).value.health==before_npc);
    // 剑与盾牌均通过同一碰撞执行器；分别验证玩家/NPC 使用主手与副手格挡。
    pose_probe.miss=false;
    for(bool with_shield:{false,true}){
        if(with_shield){
            CHECK(inventory.add_player("nautilus_shield",1)==gamekit::inventory::InventoryError::none);
            CHECK(inventory.equip_definition(player.id,NAUTILUS_GEAR_SHIELD,changed)&&changed);
            CHECK(inventory.equip_npc(raider.id,NAUTILUS_GEAR_SHIELD+1));
            CHECK(actions.guard_gear(player)==NAUTILUS_GEAR_SHIELD+1&&actions.guard_gear(raider)==NAUTILUS_GEAR_SHIELD+1);
        }
    for(auto* source:{&player,&raider}){
        auto& defender=source==&player?raider:player;
        actions.clear_actor_actions(*source);actions.clear_actor_actions(defender);
        source->status.clear();defender.status.clear();*source->control={};*defender.control={};
        source->stance_=NAUTILUS_WALK;defender.stance_=NAUTILUS_WALK;
        const auto defense=characters.get_snapshot(defender.id).value;
        CHECK(characters.apply_stamina_delta(defender.id,defense.effective_attributes.max_stamina-defense.stamina));
        CHECK(ActorInputController::submit(defender,0,0,NAUTILUS_INPUT_SECONDARY,0,0)==NAUTILUS_OK);
        actions.stop_sustained(defender);
        movement.update_actor(defender,.02,actions,false);
        CHECK(defender.stance_==NAUTILUS_GUARD);
        const auto hp=characters.get_snapshot(defender.id).value.health;
        const auto stats=characters.get_snapshot(source->id).value;
        CHECK(characters.apply_stamina_delta(source->id,stats.effective_attributes.max_stamina-stats.stamina));
        CHECK(actions.submit_ability({NAUTILUS_PRIMARY_ACTION,defender.id,{},source->id}));
        for(int i=0;i<60&&actions.attack_remaining(*source)>0;++i){battle.advance_ability(*source,.02,0);actions.finish_ability(*source);}
        CHECK(characters.get_snapshot(defender.id).value.health==hp);
        CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==source->id&&impacts[0].target_id==defender.id);
        CHECK((impacts[0].flags&NAUTILUS_IMPACT_PERFECT_GUARD)!=0);
    }
    }
    CHECK(pose_probe.shield_calls>0&&pose_probe.sword_guard_calls>0);
    // 销毁装备绑定前必须卸下；释放后玩家库存与属性不受影响。
    const auto old_id=archer.id;
    inventory.release_npc(old_id);CHECK(inventory.worn_for(old_id,0)==0);
    CHECK(characters.destroy(old_id)==ch::CharacterError::none);
    const auto replacement=characters.create("nautilus_player","raiders");CHECK(replacement);
    actors.assign_id(3,replacement.value);
    CHECK(!actions.submit_ability({NAUTILUS_PRIMARY_ACTION,target.id,{},old_id}));
    CHECK(inventory.worn_for(player.id,0)==NAUTILUS_GEAR_SWORD+1);
    return 0;
}
