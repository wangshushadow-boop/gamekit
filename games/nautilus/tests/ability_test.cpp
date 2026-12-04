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
    const auto sword_set=weapons.profile(sword).moveset_index;
    const auto* light=abilities.resolve(NAUTILUS_PLAYER,sword_set,false).attack;
    CHECK(light&&light->id=="sword_attack_01"&&light->movement_scale==0);
    const auto* second=abilities.next(*light);
    CHECK(second&&second->id=="sword_attack_02");
    CHECK(abilities.next(*second)->id=="sword_attack_03");
    CHECK(abilities.resolve(NAUTILUS_PLAYER,sword_set,true).attack->id=="sword_heavy");
    CHECK(!abilities.resolve(NAUTILUS_PLAYER,weapons.profile(tool).moveset_index,true).attack);
    CHECK(weapons.gathers(tool,abilities)&&!weapons.gathers(sword,abilities));
    CHECK(weapons.projectile(bow,abilities)&&!weapons.projectile(sword,abilities));
    CHECK(weapons.profile(NAUTILUS_GEAR_SHIELD+1).guard);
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
        out<<"schema_version: 1\nweapons:\n"
             "  - {item_id: nautilus_tool, moveset: sword, range_source: normal, range_m: 3, draw_s: 0, projectile_speed_mps: 0, guard: false}\n"
             "  - {item_id: nautilus_sword, moveset: sword, range_source: sword, range_m: 0, draw_s: 0, projectile_speed_mps: 0, guard: false}\n"
             "  - {item_id: nautilus_bow, moveset: bow, range_source: bow, range_m: 0, draw_s: 0.8, projectile_speed_mps: 40, guard: false}\n";
        CHECK(out.good());
    }
    WeaponSystem shared;shared.load(fixture,abilities,GearCatalog::load(root));
    CHECK(shared.profile(tool).moveset_index==shared.profile(sword).moveset_index);
    CHECK(abilities.resolve(NAUTILUS_PLAYER,shared.profile(tool).moveset_index,false).attack==light);
    CHECK(shared.range(tool,config,1)==3);
    CHECK(shared.draw_time(bow,config)==.8&&shared.projectile_speed(bow,config)==40);
    std::filesystem::remove_all(fixture);
    // 错误引用不能破坏当前能力库。
    auto invalid=load_attack_definitions(root/"templates/combat/actions.yaml");
    invalid.front().next_action="nonexistent";
    bool rejected=false;
    try{abilities.replace_actions(std::move(invalid));}catch(const std::runtime_error&){rejected=true;}
    CHECK(rejected&&abilities.resolve(NAUTILUS_PLAYER,sword_set,false).attack==light);
    // 实际装备事务决定下一次攻击动作，而不是直接改写状态机。
    Game game(root,42);game.grant_starter_items();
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
