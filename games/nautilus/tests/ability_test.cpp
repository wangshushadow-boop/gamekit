#include "combat_fixture.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <iterator>
#include <cmath>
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
    CHECK(weapons.projectile(bow)&&!weapons.projectile(sword));
    constexpr auto shield=NAUTILUS_GEAR_SHIELD+1;
    CHECK(weapons.can_guard(shield)&&!weapons.moveset_index(shield));
    CHECK(weapons.can_guard(sword)&&weapons.moveset_index(sword));
    CHECK(!weapons.can_guard(tool)&&weapons.binding(tool,0,InputChannel::secondary).kind==BindingKind::none);
    CHECK(weapons.binding(sword,0,InputChannel::secondary).gear==sword);
    CHECK(weapons.binding(sword,shield,InputChannel::secondary).gear==shield);
    CHECK(weapons.binding(bow,shield,InputChannel::secondary).kind==BindingKind::aim);
    CHECK(weapons.range(shield)==0);
    CHECK(weapons.range(sword)==2);
    CHECK(weapons.draw_time(bow)==.6&&weapons.range(bow)==25&&weapons.max_range()==25);
    CHECK(weapons.profile(sword).guard->animation=="sword_block");
    CHECK(weapons.profile(sword).guard->stamina==12&&weapons.profile(sword).guard->perfect_stamina==4);
    CHECK(!weapons.profile(tool).attack->projectile&&weapons.draw_time(tool)==0);

    CHECK(!abilities.resolve(NAUTILUS_RABBIT,0,false).innate);
    const auto* beast=abilities.resolve(NAUTILUS_BEAST,0,false).innate;
    CHECK(beast&&beast->id=="beast_charge"&&beast->active_s==.8);
    // 两个装备实例可授予同一套连击，撤销一件不会影响另一个来源。
    auto granted=abilities.bind(NAUTILUS_PLAYER,{AttackSource{sword_set,101},AttackSource{sword_set,102}});
    CHECK(granted.set.contains(light->id,101)&&granted.set.contains(second->id,102));
    CHECK(granted.set.contains("sword_heavy",101)&&!granted.set.contains(beast->id));
    CHECK(granted.set.revoke_by_source(101)>0);
    CHECK(!granted.set.contains(light->id,101)&&granted.set.contains(light->id,102));
    const auto innate=abilities.bind(NAUTILUS_BEAST,{});
    CHECK(innate.set.contains(beast->id,body_source)&&!innate.set.contains(light->id));
    CHECK(innate.set.can_activate(beast->id,{})==gamekit::ability::Error::missing_tags);
    CHECK(innate.set.can_activate(beast->id,{action_tags::alive,{},body_source})==gamekit::ability::Error::none);
    // 动作集索引与角色类别无关；同一套定义可被多种角色能力引用。
    CHECK(abilities.resolve(NAUTILUS_BEAST,sword_set,false).attack==light);
    // 不同装备通过配置引用同一动作集；不复制动作时序，射程仍可独立设置。
    const auto fixture=root/"p3_ability_fixture";
    std::filesystem::create_directories(fixture/"templates/combat");
    {
        std::ofstream out(fixture/"templates/combat/weapons.yaml");
        out<<"schema_version: 4\nweapons:\n"
             "  - {item_id: nautilus_tool, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: weapon, range_m: 3, projectile: null}, guard: {geometry: sword, socket: weapon, animation: sword_block, half_angle_deg: 65, damage_factor: 0.25, stamina: 12, perfect_stamina: 4}}, bindings: {primary: {ability: attack, priority: 10}, secondary: {ability: guard, priority: 10}}}\n"
             "  - {item_id: nautilus_sword, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: weapon, range_m: 2, projectile: null}}, bindings: {primary: {ability: none, priority: 0}, secondary: {ability: attack, priority: 10}}}\n"
             "  - {item_id: nautilus_bow, occupies_off_hand: true, switch_animation: sword_idle, capabilities: {attack: {moveset: bow, socket: projectile, range_m: 25, projectile: {draw_s: 0.8, speed_mps: 40, min_speed_factor: 0.55, min_damage_factor: 0.7, max_damage_factor: 1.5, launch_height_m: 1.15, embedded_s: 0.45, geometry: bow, prepare_animation: ranged_bow_draw, aim_animation: ranged_bow_idle}}, guard: {geometry: shield, socket: projectile, animation: sword_block, half_angle_deg: 65, damage_factor: 0.25, stamina: 12, perfect_stamina: 4}}, bindings: {primary: {ability: attack, priority: 10}, secondary: {ability: guard, priority: 10}}}\n";
        std::ifstream original(root/"templates/combat/weapons.yaml");
        std::string definitions((std::istreambuf_iterator<char>(original)),{});
        out<<definitions.substr(definitions.find("  - item_id: unarmed"));
        CHECK(out.good());
    }
    WeaponSystem shared;shared.load(fixture,abilities,GearCatalog::load(root));
    CHECK(shared.moveset_index(tool)==shared.moveset_index(sword));
    CHECK(abilities.resolve(NAUTILUS_PLAYER,shared.moveset_index(tool),false).attack==light);
    CHECK(shared.range(tool)==3);
    CHECK(shared.draw_time(bow)==.8&&shared.profile(bow).attack->projectile->speed_mps==40);
    CHECK(shared.can_guard(tool)&&!shared.can_guard(sword)&&shared.binding(bow,shield,InputChannel::secondary).gear==bow);
    // 严格拒绝旧版本、未绑定能力、未知能力和无效优先级，失败不污染当前定义。
    const auto check_invalid=[&](std::string_view yaml){
        {std::ofstream out(fixture/"templates/combat/weapons.yaml");out<<yaml;}
        bool rejected=false;try{shared.load(fixture,abilities,GearCatalog::load(root));}catch(const std::exception&){rejected=true;}
        CHECK(rejected&&shared.can_guard(tool)&&shared.range(tool)==3);
    };
    check_invalid("schema_version: 3\nweapons: []\n");
    const std::string prefix="schema_version: 4\nweapons: [{item_id: nautilus_sword, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {guard: {geometry: sword, socket: weapon, animation: sword_block, half_angle_deg: 65, damage_factor: 0.25, stamina: 12, perfect_stamina: 4}}, bindings: ";
    check_invalid(prefix+"{primary: {ability: none, priority: 0}, secondary: {ability: none, priority: 0}}}]");
    check_invalid(prefix+"{primary: {ability: attack, priority: 1}, secondary: {ability: guard, priority: 1}}}]");
    check_invalid(prefix+"{primary: {ability: guard, priority: 0}, secondary: {ability: none, priority: 0}}}]");
    check_invalid(prefix+"{primary: {ability: guard, priority: 1001}, secondary: {ability: none, priority: 0}}}]");
    std::filesystem::remove_all(fixture);
    // 错误引用不能破坏当前能力库。
    auto invalid=load_attack_definitions(root/"templates/combat/actions.yaml");
    invalid.front().next_action="nonexistent";
    bool rejected=false;
    try{abilities.replace_actions(std::move(invalid));}catch(const std::runtime_error&){rejected=true;}
    CHECK(rejected&&abilities.resolve(NAUTILUS_PLAYER,sword_set,false).attack==light);
    // 实际装备事务决定下一次攻击动作，而不是直接改写状态机。
    LocalGame game(root,42);game.grant_starter_items();
    CHECK(game->unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
    CHECK(game->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);game.update(20);
    CHECK(game->snapshot().stance==NAUTILUS_GUARD);
    CHECK(game->submit_input(0,0,0,0)==NAUTILUS_OK);game.update(20);
    CHECK(game->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);
    game.update(20);
    CHECK(std::string_view(game->attack_state().action_id)=="sword_attack_01");
    uint64_t bow_item=0;
    for(const auto& item:game->player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_bow")bow_item=item.id;
    CHECK(bow_item&&game->equip_item(bow_item)==NAUTILUS_DENIED);
    for(int i=0;i<100&&game->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)game.update(20);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    CHECK(game->equip_item(bow_item)==NAUTILUS_OK);
    CHECK(game->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);
    game.update(20);
    CHECK(game->attack_state().gear==bow&&std::string_view(game->attack_state().action_id)=="bow_light");
    // 调参只替换能力数值及动画，原始配置失败时不改变权威定义。
    {
        LocalGame tuned(root,42);tuned.grant_starter_items();
        CHECK(tuned->unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
        std::ifstream source(root/"templates/combat/weapons.yaml");
        std::string changed{std::istreambuf_iterator<char>(source),{}};
        const auto change=[&](std::string_view from,std::string_view to){
            const auto at=changed.find(from);CHECK(at!=std::string::npos);changed.replace(at,from.size(),to);
        };
        change("range_m: 2.0","range_m: 4.2");
        change("animation: sword_block","animation: sword_regular_a");
        change("stamina: 12","stamina: 7");
        tuned.apply_tuning(NAUTILUS_TUNING_WEAPONS,changed.c_str(),true);
        tuned.apply_tuning(NAUTILUS_TUNING_WEAPONS,changed.c_str(),false);
        std::vector<nautilus_actor_combat_frame> frames(tuned->combat_actor_count());tuned->read_combat_actors(frames);
        CHECK(std::string_view(frames[0].guard_animation)=="sword_regular_a");
        CHECK(tuned->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);tuned.update(20);
        CHECK(std::abs(tuned->attack_state().debug.attack_range_m-4.2)<1e-9);
        bool blocked=false;try{tuned.apply_tuning(NAUTILUS_TUNING_WEAPONS,changed.c_str(),false);}catch(const std::exception&){blocked=true;}
        CHECK(blocked);
        for(int i=0;i<100&&tuned->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)tuned.update(20);
        change("range_m: 4.2","range_m: 0");
        blocked=false;try{tuned.apply_tuning(NAUTILUS_TUNING_WEAPONS,changed.c_str(),false);}catch(const std::exception&){blocked=true;}
        CHECK(blocked);
        CHECK(tuned->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);tuned.update(20);
        CHECK(std::abs(tuned->attack_state().debug.attack_range_m-4.2)<1e-9);
    }
    // 完整会话使用同一配置交换输入语义；副手可通过右键攻击，主手可通过左键格挡。
    namespace fs=std::filesystem;
    const auto routed_root=root/"p2_input_binding_fixture";
    fs::remove_all(routed_root);fs::create_directories(routed_root);
    fs::copy(root/"templates",routed_root/"templates",fs::copy_options::recursive);
    fs::copy_file(root/"world.yaml",routed_root/"world.yaml");fs::copy_file(root/"combat.yaml",routed_root/"combat.yaml");
    std::ifstream in(root/"templates/combat/weapons.yaml");std::string yaml{std::istreambuf_iterator<char>(in),{}};
    const auto replace_row=[&](std::string_view id,const std::string& row){
        const auto start=yaml.find("  - item_id: "+std::string(id));CHECK(start!=std::string::npos);
        const auto end=yaml.find("  - item_id:",start+3);yaml.replace(start,end==std::string::npos?yaml.size()-start:end-start,row);
    };
    replace_row("nautilus_sword","  - {item_id: nautilus_sword, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: weapon, range_m: 2.4, projectile: null}, guard: {geometry: sword, socket: weapon, animation: sword_block, half_angle_deg: 65, damage_factor: 0.25, stamina: 12, perfect_stamina: 4}}, bindings: {primary: {ability: guard, priority: 20}, secondary: {ability: attack, priority: 10}}}\n");
    replace_row("nautilus_shield","  - {item_id: nautilus_shield, occupies_off_hand: false, switch_animation: sword_idle, capabilities: {attack: {moveset: sword, socket: shield, range_m: 1.8, projectile: null}, guard: {geometry: shield, socket: shield, animation: sword_block, half_angle_deg: 65, damage_factor: 0.25, stamina: 12, perfect_stamina: 4}}, bindings: {primary: {ability: guard, priority: 10}, secondary: {ability: attack, priority: 30}}}\n");
    {std::ofstream out(routed_root/"templates/combat/weapons.yaml");out<<yaml;}
    {
        LocalGame routed(routed_root,42);routed.grant_starter_items();
        std::vector<nautilus_actor_combat_frame> frames(routed->combat_actor_count());routed->read_combat_actors(frames);
        CHECK(frames[0].primary_binding==NAUTILUS_BIND_GUARD&&frames[0].primary_gear==sword);
        CHECK(frames[0].secondary_binding==NAUTILUS_BIND_ATTACK&&frames[0].secondary_gear==shield);
        CHECK(routed->submit_input(0,0,NAUTILUS_INPUT_PRIMARY,0)==NAUTILUS_OK);routed.update(20);
        CHECK(routed->snapshot().stance==NAUTILUS_GUARD);
        CHECK(routed->submit_input(0,0,0,NAUTILUS_SECONDARY_ATTACK_PRESS,UINT64_MAX)==NAUTILUS_OK);routed.update(20);
        CHECK(routed->attack_state().gear==shield&&routed->attack_state().stage==NAUTILUS_ATTACK_PREPARE);
        CHECK(routed->submit_input(0,0,0,NAUTILUS_ATTACK_RELEASE)==NAUTILUS_OK);routed.update(20);
        CHECK(routed->attack_state().stage==NAUTILUS_ATTACK_PREPARE); // 错误通道释放不得结束蓄力
        for(int i=0;i<60;++i)routed.update(20);
        CHECK(routed->attack_state().gear==shield&&routed->attack_state().heavy);
        CHECK(routed->submit_input(0,0,0,NAUTILUS_SECONDARY_ATTACK_RELEASE)==NAUTILUS_OK);routed.update(20);
        CHECK(routed->attack_state().gear==shield&&routed->attack_state().stage==NAUTILUS_ATTACK_WINDUP);
        CHECK(routed->unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_DENIED);
        for(int i=0;i<100&&routed->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)routed.update(20);
        CHECK(routed->unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
        CHECK(routed->submit_input(0,0,0,NAUTILUS_SECONDARY_ACTION,UINT64_MAX)==NAUTILUS_OK);routed.update(20);
        CHECK(routed->attack_state().gear==sword); // 副手移除后，同一输入自动解析到主手
        for(int i=0;i<100&&routed->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)routed.update(20);
        CHECK(routed->bind_quickslot(0,shield)==NAUTILUS_OK);
        CHECK(routed->submit_input(0,0,0,NAUTILUS_QUICKSLOT_1)==NAUTILUS_OK);
        for(int i=0;i<40;++i)routed.update(20);
        CHECK(routed->instance_quickbar().off_hand!=0&&routed->instance_quickbar().held!=0);
        routed->read_combat_actors(frames);CHECK(frames[0].secondary_gear==shield);
        // 启动采样检查必须包含副手攻击真实挂点，不只验证主手剑。
        struct Probe{unsigned offhand_attack=0;};Probe probe;
        routed.set_pose_sampler([](void* u,const nautilus_pose_sample_request* q,nautilus_socket_frame* result)->int32_t{
            if(q->gear==NAUTILUS_GEAR_SHIELD+1&&std::string_view(q->animation)!="sword_block"){
                if(q->socket!=1)return -1;++static_cast<Probe*>(u)->offhand_attack;
            }
            *result={q->origin,{1,0,0},{0,1,0},{0,0,1}};return 0;
        },&probe);
        routed->validate_pose_sampler();CHECK(probe.offhand_attack>0);
    }
    // 仅配置交换输入，NPC 的意图也必须自动改用次通道，不走玩家专用路径。
    {std::ofstream out(routed_root/"templates/combat/actors.yaml");out<<"schema_version: 1\nactors:\n  - {x_m: 0, z_m: -1, faction: raiders, gear: [nautilus_sword, nautilus_shield], spares: []}\n";}
    {
        LocalGame routed(routed_root,42);
        std::vector<nautilus_actor_combat_frame> frames(routed->combat_actor_count());
        CHECK(frames.size()==2);routed->read_combat_actors(frames);
        CHECK(test::place_player_in_view(routed,frames[1].id,1.5));
        routed.grant_starter_items();
        routed.set_spatial_query({[](void*,const double*,const double*,uint32_t,double,double,int32_t)->int32_t{return 0;},nullptr});
        bool attacked=false;
        for(int i=0;i<160&&!attacked;++i){
            routed.update(20);routed->read_combat_actors(frames);
            if(frames[1].stage>0){CHECK(frames[1].gear==shield);attacked=true;}
        }
        CHECK(attacked);
    }
    fs::remove_all(routed_root);
    return 0;
}
