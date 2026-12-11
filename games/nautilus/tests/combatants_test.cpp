#include "combat_fixture.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(int argc,char** argv){
    CHECK(argc==2);
    namespace fs=std::filesystem;
    const fs::path root(argv[1]),fixture=root/"combatants_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);fs::copy(root/"templates",fixture/"templates",fs::copy_options::recursive);
    fs::copy_file(root/"world.yaml",fixture/"world.yaml");fs::copy_file(root/"combat.yaml",fixture/"combat.yaml");
    {std::ofstream file(fixture/"templates/combat/actors.yaml");
     file<<"schema_version: 1\nactors:\n"
           "  - {x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: [nautilus_bow]}\n"
           "  - {x_m: 1, z_m: -1, faction: settlers, gear: [nautilus_sword], spares: []}\n";}
    LocalGame game(fixture,42);
    CHECK(game->combat_actor_count()==3);
    std::vector<nautilus_actor_combat_frame> rows(game->combat_actor_count());
    game->read_combat_actors(rows);
    CHECK(rows[0].id==game->snapshot().actors[0].id);
    CHECK(rows[1].id!=rows[2].id&&rows[1].gears[0]==NAUTILUS_GEAR_SWORD+1&&rows[1].gears[1]==NAUTILUS_GEAR_SHIELD+1);
    CHECK(rows[2].gears[0]==NAUTILUS_GEAR_SWORD+1);
    bool action=false;
    for(int i=0;i<200&&!action;++i){
        game.update(20);game->read_combat_actors(rows);
        action=rows[1].stage>0||rows[2].stage>0||rows[1].switch_phase>=0||rows[2].switch_phase>=0;
    }
    CHECK(action); // 真实 LocalGame 调度，而不是只调用独立执行器
    // 策略独立验证：两手候选同时存在时，依据射程、消耗、机会窗口选择，不按通道固定优先。
    NpcSystem npc;npc.load_rules(root);
    AbilityOptions candidates;candidates.stamina=100;
    candidates.attacks[0]={1,11,InputChannel::primary,AbilityKind::melee,false,true,2,8,.18,.56,.1,1};
    candidates.attacks[1]={1,11,InputChannel::primary,AbilityKind::melee,true,true,2,18,.315,.904,.29,1.6};
    candidates.attacks[2]={2,22,InputChannel::secondary,AbilityKind::projectile,false,true,25,6,.3,.72,.6,1};
    CHECK(npc.choose_attack(candidates,1,false)->option.channel==InputChannel::primary);
    CHECK(npc.choose_attack(candidates,15,false)->option.channel==InputChannel::secondary);
    CHECK(npc.choose_attack(candidates,1,true)->option.heavy);
    candidates.stamina=7;CHECK(npc.choose_attack(candidates,1,true)->option.gear==2);
    candidates.stamina=0;CHECK(!npc.choose_attack(candidates,1,true));
    candidates.stamina=100;candidates.attacks[2].admissible=false;
    CHECK(npc.choose_attack(candidates,15,false)->option.gear==1);
    // 真实 LocalGame 调度：两通道同时为攻击，距离使副手得分更高。
    // 通过真实视野在观察者前方放置目标，距离超出主手射程但处于副手射程。
    {
        std::ifstream source(root/"templates/combat/weapons.yaml");
        std::string yaml{std::istreambuf_iterator<char>(source),{}};
        const auto at=yaml.find("  - item_id: nautilus_shield");CHECK(at!=std::string::npos);
        // 仅替换盾牌这一项，保留排在它后面的工具和武器定义。
        const auto next=yaml.find("\n  - ",at+1);
        yaml.replace(at,next==std::string::npos?next:next+1-at,
            "  - {item_id: nautilus_shield, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: shield, range_m: 5, projectile: null}}, bindings: {primary: {ability: none, priority: 0}, secondary: {ability: attack, priority: 30}}}\n");
        {std::ofstream file(fixture/"templates/combat/weapons.yaml");file<<yaml;}
        {std::ofstream file(fixture/"templates/combat/actors.yaml");file<<"schema_version: 1\nactors:\n  - {x_m: -3.4, z_m: 0, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: []}\n";}
        LocalGame dual(fixture,42);
        const auto unobstructed=[](void*,const double*,const double*,uint32_t,double,double,int32_t)->int32_t{return 0;};
        dual.set_spatial_query({unobstructed,nullptr});
        std::vector<nautilus_actor_combat_frame> frames(dual->combat_actor_count());
        CHECK(frames.size()==2);dual->read_combat_actors(frames);
        CHECK(test::place_player_in_view(dual,frames[1].id,3.4));
        bool attacked=false;
        for(int i=0;i<150&&!attacked;++i){
            dual.update(20);dual->read_combat_actors(frames);
            if(frames[1].stage>0){CHECK(frames[1].gear==NAUTILUS_GEAR_SHIELD+1);attacked=true;}
        }
        CHECK(attacked);
    }
    // 配置必须严格校验；非法参数不能参与决策。
    {std::ofstream file(fixture/"templates/ai/combat.yaml");file<<"schema_version: 999\n";}
    bool rejected=false;try{npc.load_rules(fixture);}catch(const std::exception&){rejected=true;}
    CHECK(rejected);
    fs::remove_all(fixture);return 0;
}
