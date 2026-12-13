#include "combat_fixture.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
// 只增加数据即可生成新定义。身份按角色定义校验，外观、行为、阵营及实例互不绑定。
static void check_actor_definitions(const std::filesystem::path& fixture){
    const auto actors=fixture/"config/definitions/actors";
    std::ofstream(actors/"bosses.yaml",std::ios::app)
        <<"\n  - {id: frost_guardian, extends: shell_guardian, name: 霜卫, appearance: rabbit, attributes: {attack: 17}}\n";
    std::ofstream(actors/"players.yaml",std::ios::app)
        <<"\n  - {id: explorer, extends: nautilus_player, name: 探险者, attributes: {max_health: 40}}\n";
    PlanetGeneration generation;
    generation.actors="- {definition_id: frost_guardian, x_m: 3, z_m: 0}\n"
                      "- {definition_id: frost_guardian, x_m: -4, z_m: 0, faction: settlers}\n";
    LocalGame game(fixture,42,1,1,1,generation);
    const auto initial=game->snapshot();
    CHECK(initial.actor_count==3&&initial.actors[1].kind==NAUTILUS_APPEARANCE_RABBIT&&initial.actors[1].hp==80);
    CHECK(initial.actors[1].attack==17&&initial.actors[1].id!=initial.actors[2].id);
    const auto saved=game->capture_planet(0);
    CHECK(saved.spawns[0].kind==EntityKind::boss&&saved.spawns[0].definition_id=="frost_guardian");
    CHECK(saved.spawns[0].faction=="raiders"&&saved.spawns[1].faction=="settlers");
    // 首领初始使用从 hunt 派生的 defend，切换同算法行为或调整父模板均不重建实例。
    auto alert=[&]{
        std::vector<nautilus_hurt_body> debug(game->actor_count());
        game->read_hurt_bodies(debug);
        return debug[1].alert_range_m;
    };
    CHECK(alert()==8);
    game.apply_section("definitions.profiles[hunt].alert_range_m","16",false);
    CHECK(alert()==8);
    game.apply_section("definitions.bosses[frost_guardian].behavior_id","hunt",false);
    CHECK(alert()==16);
    game.apply_section("definitions.profiles[hunt].alert_range_m","14",false);
    CHECK(alert()==14&&game->snapshot().actors[1].id==initial.actors[1].id);
    bool bad_behavior=false;
    try{game.apply_section("definitions.profiles[hunt].leash_m","10",false);}
    catch(const std::exception&){bad_behavior=true;}
    CHECK(bad_behavior&&alert()==14);
    game.apply_section("definitions.bosses[frost_guardian].attributes.max_health","95",false);
    const auto updated=game->snapshot();
    CHECK(updated.actors[1].max_health==95&&updated.actors[1].hp==80&&updated.actors[1].id==initial.actors[1].id);
    CHECK(updated.actors[2].max_health==95&&updated.actors[2].hp==80);
    bool rejected=false;
    try{game.apply_section("definitions.bosses[frost_guardian].innate_ability_id","missing",false);}
    catch(const std::exception&){rejected=true;}
    CHECK(rejected&&game->snapshot().actors[1].max_health==95);
    game.apply_section("progression.player_definition_id","explorer",false);
    auto guest=game.create_test_player(2);
    CHECK(guest&&game.capture_member(guest).definition_id=="explorer"&&game.capture_player().definition_id=="nautilus_player");

    // 重载倒地中的首领，下次刷新生成新实例并保留原定义。
    LocalGame resumed(fixture,42,1,1,1,generation);
    auto state=saved;
    state.spawns.front().hp=0;state.spawns.front().rest=.04;
    state.spawns.back().hp=32;
    CHECK(resumed.restore_player_and_planet(game.capture_player(),state));
    CHECK(resumed->snapshot().actors[1].mode==NAUTILUS_REST&&resumed->snapshot().actors[2].hp==32);
    resumed.update(60);
    const auto after=resumed->capture_planet(3);
    CHECK(after.spawns.front().definition_id=="frost_guardian"&&after.spawns.front().hp==80);
    CHECK(after.spawns.front().id!=saved.spawns.front().id&&after.spawns.back().id==saved.spawns.back().id);

    generation.actors="[]";
    LocalGame empty(fixture,42,1,1,1,generation);
    CHECK(empty->actor_count()==1&&empty->capture_planet(0).spawns.empty());
    for(const auto* invalid:{"[{definition_id: missing, count: 1}]","[{definition_id: explorer, count: 1}]",
                             "[{definition_id: frost_guardian, count: 0}]","[{definition_id: frost_guardian, count: 2, x_m: 1}]"}){
        generation.actors=invalid;
        rejected=false;
        try{LocalGame bad(fixture,42,1,1,1,generation);}
        catch(const std::exception&){rejected=true;}
        CHECK(rejected);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);
    namespace fs=std::filesystem;
    const fs::path root(argv[1]),fixture=root/"combatants_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    check_actor_definitions(fixture);
    const auto spawn_path=fixture/"config/definitions/spawns/spawns.yaml";
    auto spawns=YAML::LoadFile(spawn_path.string());
    spawns["definitions"][0]["actors"]=YAML::Load(
        "- {definition_id: nautilus_raider, x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: [nautilus_bow]}\n"
        "- {definition_id: nautilus_raider, x_m: 1, z_m: -1, faction: settlers, gear: [nautilus_sword], spares: []}\n");
    std::ofstream(spawn_path)<<spawns;
    LocalGame game(fixture,42);
    CHECK(game->combat_actor_count()==3);
    std::vector<nautilus_actor_combat_frame> rows(game->combat_actor_count());
    game->read_combat_actors(rows);
    CHECK(rows[0].id==game->snapshot().actors[0].id);
    CHECK(rows[1].id!=rows[2].id&&rows[1].gears[0]==NAUTILUS_GEAR_SWORD+1&&rows[1].gears[1]==NAUTILUS_GEAR_SHIELD+1);
    CHECK(rows[2].gears[0]==NAUTILUS_GEAR_SWORD+1);
    // 出生朝向沿径向向外，明确将玩家放进第一名敌人的视野，避免依赖随机巡逻。
    CHECK(test::place_player_in_view(game,rows[1].id,1.5));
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
        const auto weapons="config/definitions/abilities/weapons.yaml";
        auto battle=YAML::LoadFile((root/weapons).string());
        for(YAML::Node row:battle["definitions"])
            if(row["id"].as<std::string>()=="nautilus_shield")row=YAML::Load("{id: nautilus_shield, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: shield, range_m: 5, projectile: null}}, bindings: {primary: {ability: none, priority: 0}, secondary: {ability: attack, priority: 30}}}");
        std::ofstream(fixture/weapons)<<battle;
        spawns["definitions"][0]["actors"]=YAML::Load(
            "- {definition_id: nautilus_raider, x_m: -3.4, z_m: 0, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: []}");
        std::ofstream(spawn_path)<<spawns;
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
    {std::ofstream file(fixture/"config/behavior.yaml");file<<"schema_version: 999\n";}
    bool rejected=false;try{npc.load_rules(fixture);}catch(const std::exception&){rejected=true;}
    CHECK(rejected);
    fs::remove_all(fixture);return 0;
}
