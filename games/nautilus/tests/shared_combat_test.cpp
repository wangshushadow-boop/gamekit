// 玩家与 NPC 共享武器动作的独立集成场景，不依赖 Game、Godot 或玩家专属控制器。
#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/systems/npc_system.hpp"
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
        [](void* u,ActorId source,ActorId target){static_cast<Ports*>(u)->battle->select_melee_target(source,target);},
        [](void* u,ActorId source,double charge){static_cast<Ports*>(u)->battle->loose_arrow(source,charge);},
        [](void*,const ActorCommand&){},[](void*,uint32_t){},[](void*){}};
    ActionSystem actions(config,actors,characters,inventory,weapons,abilities,spatial,rules,
        load_action_policies(root/"templates/action/policies.yaml"),load_status_rules(root/"templates/status/effects.yaml"),effects);
    ports.actions=&actions;
    std::vector<nautilus_resource> resources;const std::vector<nautilus_scenery> scenery;const std::vector<nautilus_building> buildings;
    uint64_t tick=1;
    CombatEffects combat_effects{&ports,[](void*,size_t){},
        [](void* u,ActorId source,ActorId target){static_cast<Ports*>(u)->actions->request_attack({NAUTILUS_PRIMARY_ACTION,target,{},source});},
        [](void*,uint32_t){},[](void*,const nautilus_resource&){return false;},[](void*,nautilus_resource&){}};
    CombatExecutor battle(config,actors,characters,inventory,weapons,abilities,spatial,movement,actions,rules,planet,resources,scenery,buildings,tick,combat_effects);
    ports.battle=&battle;
    CHECK(actions.can_attack(raider.id,target.id));
    CHECK(!actions.can_attack(raider.id,archer.id)&&!actions.can_attack(player.id,target.id));
    CHECK(!actions.can_attack(raider.id,raider.id)&&!actions.can_attack(raider.id,UINT64_MAX));
    const auto before=characters.get_snapshot(raider.id).value;
    CHECK(!actions.request_attack({NAUTILUS_PRIMARY_ACTION,archer.id,{},raider.id}));
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina);
    // 同一个武器模板提供同一个动作定义；没有复制 NPC 动作时序。
    CHECK(actions.entry_attack(raider,false)==actions.entry_attack(player,false));
    const auto* definition=actions.entry_attack(raider,false);CHECK(definition);
    CHECK(actions.request_attack({NAUTILUS_PRIMARY_ACTION,raider.id,{},player.id}));
    CHECK(player.combat->attack_definition_==definition);
    actions.cancel_attack(player);
    const auto hp=characters.get_snapshot(target.id).value.health;
    const auto player_hp=characters.get_snapshot(player.id).value.health;
    CHECK(actions.request_attack({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    CHECK(raider.combat&&raider.combat->attack_definition_==definition&&actions.melee_target_index(raider)==2);
    CHECK(characters.get_snapshot(raider.id).value.stamina==before.stamina-definition->stamina_cost);
    CHECK(actions.any_attack_active());
    CHECK(battle.update_npc_weapon(raider,.02));
    CHECK(characters.get_snapshot(target.id).value.health==hp); // 前摇不能命中
    CHECK(actions.request_attack({NAUTILUS_PRIMARY_ACTION,target.id,{},raider.id}));
    for(int i=0;i<100&&raider.combat->combo_step_!=2;++i)battle.update_npc_weapon(raider,.02);
    CHECK(raider.combat->combo_step_==2);
    CHECK(characters.get_snapshot(target.id).value.health<hp);
    CHECK(characters.get_snapshot(player.id).value.health==player_hp);
    std::array<nautilus_impact,16> impacts{};
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==raider.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(raider);
    // NPC 弓箭从自己所在位置发射，使用自己的装备与体力；箭矢命中允许下标 0 以外的目标。
    archer.pose.f=toward(archer.pose.p,target.pose.p);
    CHECK(actions.request_attack({NAUTILUS_PRIMARY_ACTION,target.id,{},archer.id}));
    const auto old_hp=characters.get_snapshot(target.id).value.health;
    for(int i=0;i<100&&!battle.arrow_count();++i)battle.update_npc_weapon(archer,.02);
    CHECK(battle.arrow_count()==1);
    for(int i=0;i<100&&battle.arrow_count();++i)battle.advance_arrows(.02);
    CHECK(characters.get_snapshot(target.id).value.health<old_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==archer.id&&impacts[0].target_id==target.id);
    actions.cancel_attack(archer);
    // 自身能力不依赖玩家下标；野兽可以反击敌对 NPC，仍禁止同阵营动物互伤。
    beast.pose=place(0,1,config.radius);spatial.update_actor(actors,beast);
    const auto raider_hp=characters.get_snapshot(raider.id).value.health;
    CHECK(actions.request_attack({NAUTILUS_PRIMARY_ACTION,raider.id,{},beast.id}));
    CHECK(beast.mode==NAUTILUS_WINDUP&&beast.target_id==raider.id);
    for(int i=0;i<100&&beast.mode!=NAUTILUS_RECOVER;++i){beast.advance_mode(.02);battle.advance_innate(beast,.02);}
    CHECK(characters.get_snapshot(raider.id).value.health<raider_hp);
    CHECK(rules.read_impacts(impacts)==1&&impacts[0].attacker_id==beast.id&&impacts[0].target_id==raider.id);
    // 销毁装备绑定前必须卸下；释放后玩家库存与属性不受影响。
    const auto old_id=archer.id;
    inventory.release_npc(old_id);CHECK(inventory.worn_for(old_id,0)==0);
    CHECK(characters.destroy(old_id)==ch::CharacterError::none);
    const auto replacement=characters.create("nautilus_player","raiders");CHECK(replacement);
    actors.assign_id(3,replacement.value);
    CHECK(!actions.request_attack({NAUTILUS_PRIMARY_ACTION,target.id,{},old_id}));
    CHECK(inventory.worn_for(player.id,0)==NAUTILUS_GEAR_SWORD+1);
    return 0;
}
