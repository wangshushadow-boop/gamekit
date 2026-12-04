#include "nautilus/nautilus_game.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto config=load_config(root/"world.yaml");
    AbilitySystem abilities;abilities.load(root);
    WeaponSystem weapons;weapons.load(root,abilities);
    constexpr auto sword=NAUTILUS_GEAR_SWORD+1,bow=NAUTILUS_GEAR_BOW+1,tool=NAUTILUS_GEAR_TOOL+1;
    const auto sword_set=weapons.moveset_index(sword);
    const auto* light=abilities.resolve(NAUTILUS_PLAYER,sword_set,false).attack;
    CHECK(light&&light->id=="sword_attack_01"&&light->movement_scale==0);
    const auto* second=abilities.next(*light);
    CHECK(second&&second->id=="sword_attack_02");
    CHECK(abilities.next(*second)->id=="sword_attack_03");
    CHECK(abilities.resolve(NAUTILUS_PLAYER,sword_set,true).attack->id=="sword_heavy");
    CHECK(!abilities.resolve(NAUTILUS_PLAYER,weapons.moveset_index(tool),true).attack);
    CHECK(weapons.gathers(tool,abilities)&&!weapons.gathers(sword,abilities));
    CHECK(weapons.projectile(bow,abilities)&&!weapons.projectile(sword,abilities));
    constexpr auto shield=NAUTILUS_GEAR_SHIELD+1;
    CHECK(weapons.can_guard(shield)&&!weapons.moveset_index(shield));
    CHECK(weapons.can_guard(sword)&&weapons.moveset_index(sword));
    CHECK(!weapons.can_guard(tool)&&weapons.guard_gear(tool,0,abilities)==0);
    CHECK(weapons.guard_gear(sword,0,abilities)==sword);
    CHECK(weapons.guard_gear(sword,shield,abilities)==shield);
    CHECK(weapons.guard_gear(bow,shield,abilities)==0);
    CHECK(weapons.range(shield,config,1)==0);
    CHECK(weapons.range(sword,config,1)==config.sword_range_m);
    CHECK(weapons.draw_time(bow,config)==config.bow_draw_s);
    CHECK(!abilities.resolve(NAUTILUS_RABBIT,0,false).innate);
    const auto* beast=abilities.resolve(NAUTILUS_BEAST,0,false).innate;
    CHECK(beast&&beast->id=="beast_charge"&&beast->active_s==.8);
    // 动作集索引与角色类别无关；同一套定义可被多种角色能力引用。
    CHECK(abilities.resolve(NAUTILUS_BEAST,sword_set,false).attack==light);
    // 不同装备通过配置引用同一动作集；不复制动作时序，射程仍可独立设置。
    const auto fixture=root/"p3_ability_fixture";
    std::filesystem::create_directories(fixture/"templates/combat");
    {
        std::ofstream out(fixture/"templates/combat/weapons.yaml");
        out<<"schema_version: 2\nweapons:\n"
             "  - {item_id: nautilus_tool, capabilities: {attack: {moveset: sword, range_source: normal, range_m: 3, draw_s: 0, projectile_speed_mps: 0}, guard: {geometry: sword, socket: weapon}}}\n"
             "  - {item_id: nautilus_sword, capabilities: {attack: {moveset: sword, range_source: sword, range_m: 0, draw_s: 0, projectile_speed_mps: 0}}}\n"
             "  - {item_id: nautilus_bow, capabilities: {attack: {moveset: bow, range_source: bow, range_m: 0, draw_s: 0.8, projectile_speed_mps: 40}, guard: {geometry: shield, socket: projectile}}}\n";
        CHECK(out.good());
    }
    WeaponSystem shared;shared.load(fixture,abilities,GearCatalog::load(root));
    CHECK(shared.moveset_index(tool)==shared.moveset_index(sword));
    CHECK(abilities.resolve(NAUTILUS_PLAYER,shared.moveset_index(tool),false).attack==light);
    CHECK(shared.range(tool,config,1)==3);
    CHECK(shared.draw_time(bow,config)==.8&&shared.projectile_speed(bow,config)==40);
    CHECK(shared.can_guard(tool)&&!shared.can_guard(sword)&&shared.guard_gear(bow,shield,abilities)==bow);
    // 非法旧配置、空能力、重复能力及未知引用必须拒绝；失败不污染已加载定义。
    for(const char* bad:{
        "schema_version: 1\nweapons: []\n",
        "schema_version: 2\nweapons: [{item_id: nautilus_sword, capabilities: {}}]\n",
        "schema_version: 2\nweapons: [{item_id: nautilus_sword, capabilities: {guard: {geometry: sword, socket: weapon}, guard: {geometry: sword, socket: weapon}}}]\n",
        "schema_version: 2\nweapons: [{item_id: nautilus_sword, capabilities: {guard: {geometry: sword, socket: unknown}}}]\n",
        "schema_version: 2\nweapons: [{item_id: nautilus_sword, capabilities: {attack: {moveset: unknown, range_source: normal, range_m: 0, draw_s: 0, projectile_speed_mps: 0}}}]\n"}){
        {std::ofstream out(fixture/"templates/combat/weapons.yaml");out<<bad;}
        bool rejected=false;try{shared.load(fixture,abilities,GearCatalog::load(root));}catch(const std::exception&){rejected=true;}
        CHECK(rejected&&shared.can_guard(tool)&&shared.range(tool,config,1)==3);
    }
    std::filesystem::remove_all(fixture);
    // 错误引用不能破坏当前能力库。
    auto invalid=load_attack_definitions(root/"templates/combat/actions.yaml");
    invalid.front().next_action="nonexistent";
    bool rejected=false;
    try{abilities.replace_actions(std::move(invalid));}catch(const std::runtime_error&){rejected=true;}
    CHECK(rejected&&abilities.resolve(NAUTILUS_PLAYER,sword_set,false).attack==light);
    // 实际装备事务决定下一次攻击动作，而不是直接改写状态机。
    Game game(root,42);game.grant_starter_items();
    CHECK(game.unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
    CHECK(game.submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);game.update(20);
    CHECK(game.snapshot().stance==NAUTILUS_GUARD);
    CHECK(game.submit_input(0,0,0,0)==NAUTILUS_OK);game.update(20);
    CHECK(game.submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);
    game.update(20);
    CHECK(std::string_view(game.attack_state().action_id)=="sword_attack_01");
    uint64_t bow_item=0;
    for(const auto& item:game.player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_bow")bow_item=item.id;
    CHECK(bow_item&&game.equip_item(bow_item)==NAUTILUS_DENIED);
    for(int i=0;i<100&&game.attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)game.update(20);
    CHECK(game.attack_state().stage==NAUTILUS_ATTACK_IDLE);
    CHECK(game.equip_item(bow_item)==NAUTILUS_OK);
    CHECK(game.submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);
    game.update(20);
    CHECK(game.attack_state().gear==bow&&std::string_view(game.attack_state().action_id)=="bow_light");
    return 0;
}
