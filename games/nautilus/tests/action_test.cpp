#include "combat_fixture.hpp"
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

// 空挥隔离动作状态测试，不受随机怪物位置、自动接敌和几何影响。
static constexpr uint64_t no_target=UINT64_MAX;
static void step(LocalGame& g){CHECK(g.update(20)==1);}
static void attack(LocalGame& g,uint32_t action=NAUTILUS_PRIMARY_ACTION){
    CHECK(g->submit_input(0,0,0,action,no_target)==NAUTILUS_OK);step(g);
}
static void equip_sword(LocalGame& g){
    g.grant_starter_items();
    for(const auto& item:g->player_inventory().items)
        if(std::string_view(item.definition_id)=="nautilus_sword"){
            if(item.slot!=NAUTILUS_SLOT_MAIN_HAND)CHECK(g->equip_item(item.id)==0);
            return;
        }
    CHECK(false);
}
static void check_live_action_rules(const std::filesystem::path& root){
    LocalGame baseline(root,42);equip_sword(baseline);
    attack(baseline,NAUTILUS_ATTACK_PRESS);
    CHECK(baseline->attack_state().stage==NAUTILUS_ATTACK_PREPARE);
    LocalGame game(root,42);equip_sword(game);
    // 通过正式热加载入口只改蓄力策略，直接验证真实动作状态机的准入。
    const std::string policy="templates/action/policies.yaml";
    std::ifstream input(root/policy);
    std::string yaml{std::istreambuf_iterator<char>(input),{}};
    const auto pos=yaml.find("[alive, stable]",yaml.find("\ncharge:"));
    CHECK(pos!=std::string::npos);
    yaml.replace(pos,std::string_view("[alive, stable]").size(),"[alive, airborne]");
    const auto scratch=std::filesystem::current_path()/"action_preview_test";
    CHECK(std::filesystem::create_directory(scratch));
    std::filesystem::create_directories((scratch/policy).parent_path());
    std::ofstream(scratch/policy)<<yaml;
    game.apply_rules(scratch,policy,false);
    std::filesystem::remove(scratch/policy);
    std::filesystem::remove((scratch/policy).parent_path());
    std::filesystem::remove(scratch/"templates");
    std::filesystem::remove(scratch);
    attack(game,NAUTILUS_ATTACK_PRESS);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    attack(game,NAUTILUS_JUMP);
    CHECK(game->snapshot().height>0);
    attack(game,NAUTILUS_PRIMARY_ACTION);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    // 空中闪避会进入高优先级缓冲，必须独立验证，避免干扰本用例的热加载蓄力准入。
    LocalGame airborne_evade(root,42);equip_sword(airborne_evade);
    attack(airborne_evade,NAUTILUS_JUMP);
    attack(airborne_evade,NAUTILUS_STEP_EVADE);
    CHECK(airborne_evade->snapshot().dodge_phase<0);
    bool buffered_evade_started=false;
    for(int i=0;i<100&&!buffered_evade_started;++i){
        step(airborne_evade);
        buffered_evade_started=airborne_evade->snapshot().dodge_phase>=0;
    }
    CHECK(buffered_evade_started);
    attack(game,NAUTILUS_ATTACK_PRESS);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_PREPARE);
    const auto serial=game->attack_state().serial;
    attack(game,NAUTILUS_ATTACK_PRESS);
    CHECK(game->attack_state().stage==NAUTILUS_ATTACK_PREPARE&&game->attack_state().serial==serial);
}

static void until_buffer(LocalGame& g){
    for(int i=0;i<100;++i){
        const auto s=g->attack_state();
        if(s.stage==NAUTILUS_ATTACK_RECOVERY&&s.duration_s-s.elapsed_s<=.18)return;
        step(g);
    }
    CHECK(false);
}
static void until_combo(LocalGame& g,uint32_t combo){
    for(int i=0;i<100;++i){if(g->attack_state().combo_step==combo)return;step(g);}
    CHECK(false);
}
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    check_live_action_rules(root);
    const auto cfg=load_config(root/"world.yaml");
    const auto policies=load_action_policies(root/"templates/action/policies.yaml");
    CHECK(policies.evade.priority>policies.attack.priority);
    CHECK(policies.attack.permits(action_tags::alive|action_tags::stable));
    CHECK(!policies.attack.permits(action_tags::alive|action_tags::airborne));
    const auto profiles=load_attack_definitions(root/"templates/combat/actions.yaml");
    CHECK(profiles.size()==11);
    // 按下即开始准备；蓄力期间既不扣体力，也不命中，释放后续接已有前摇。
    LocalGame charged(root,42);equip_sword(charged);
    const auto charge_stamina=charged->player_attributes().stamina;
    attack(charged,NAUTILUS_ATTACK_PRESS);
    CHECK(charged->attack_state().stage==NAUTILUS_ATTACK_PREPARE);
    CHECK(charged->attack_state().attack_prepare_fraction>0);
    const auto charge_early=charged->attack_state().attack_prepare_fraction;
    for(int i=0;i<60;++i)step(charged);
    auto held=charged->attack_state();
    CHECK(held.debug.status==NAUTILUS_DEBUG_RUNNING&&held.debug.serial>0&&held.debug.applied_hits==0);
    CHECK(held.stage==NAUTILUS_ATTACK_CHARGE&&held.heavy&&held.attack_charge_phase==1);
    CHECK(held.attack_prepare_fraction>charge_early);
    CHECK(charged->player_attributes().stamina==charge_stamina);
    std::array<nautilus_impact,16> impacts{};CHECK(charged->read_impacts(impacts)==0);
    attack(charged,NAUTILUS_ATTACK_RELEASE);
    auto committed=charged->attack_state();
    CHECK(committed.stage==NAUTILUS_ATTACK_WINDUP&&committed.heavy);
    CHECK(std::abs(committed.elapsed_s/committed.windup_s-held.attack_prepare_fraction)<.001);
    CHECK(std::abs(charged->player_attributes().stamina-(charge_stamina-18))<.001);
    // 同一固定步的短按释放、快速重复点击，保留一条下一段连击。
    LocalGame quick(root,42);equip_sword(quick);
    CHECK(quick->submit_input(0,0,0,NAUTILUS_ATTACK_PRESS,no_target)==0);
    CHECK(quick->submit_input(0,0,0,NAUTILUS_ATTACK_RELEASE)==0);step(quick);
    CHECK(quick->attack_state().stage==NAUTILUS_ATTACK_PREPARE);
    CHECK(quick->submit_input(0,0,0,NAUTILUS_ATTACK_PRESS,no_target)==0);
    CHECK(quick->submit_input(0,0,0,NAUTILUS_ATTACK_RELEASE)==0);step(quick);
    CHECK(quick->attack_state().buffered);
    for(int i=0;i<100&&quick->attack_state().combo_step!=2;++i)step(quick);
    CHECK(quick->attack_state().combo_step==2&&!quick->attack_state().heavy);
    // 取消蓄力后旧的鼠标释放不再造成攻击。
    LocalGame interrupted(root,42);equip_sword(interrupted);attack(interrupted,NAUTILUS_ATTACK_PRESS);
    CHECK(interrupted->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==0);step(interrupted);
    CHECK(interrupted->snapshot().dodge_phase>=0&&interrupted->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    attack(interrupted,NAUTILUS_ATTACK_RELEASE);
    for(int i=0;i<60;++i)step(interrupted);
    CHECK(interrupted->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    CHECK(interrupted->attack_state().debug.status==NAUTILUS_DEBUG_CANCELLED);
    // 有明确目标时，按下就接敌；接敌前不显示准备姿态、无伤害。
    LocalGame approach(root,42);
    CHECK(test::place_player_in_view(approach,approach->snapshot().actors[1].id,3.4));
    equip_sword(approach);
    const auto unobstructed=[](void*,const double*,const double*,uint32_t,double,double,int32_t)->int32_t{return 0;};
    approach.set_spatial_query({unobstructed,nullptr});
    // 只注入远离受击体的挂点；是否命中仍由生产环境的 C++ 几何计算决定。
    approach.set_pose_sampler([](void*,const nautilus_pose_sample_request* q,nautilus_socket_frame* out)->int32_t{
        const auto up=scale(q->origin,1/std::sqrt(dot(q->origin,q->origin)));
        const auto f=q->forward;const Vec3 right{f.y*up.z-f.z*up.y,f.z*up.x-f.x*up.z,f.x*up.y-f.y*up.x};
        *out={add(q->origin,scale(up,4.)),right,f,up};return 0;
    },nullptr);
    const auto start=approach->snapshot();
    CHECK(approach->submit_input(0,0,0,NAUTILUS_ATTACK_PRESS,start.actors[1].id)==0);step(approach);
    CHECK(approach->attack_state().stage==NAUTILUS_ATTACK_APPROACH);
    CHECK(approach->attack_state().attack_prepare_fraction==0);
    CHECK(angular(approach->snapshot().actors[0].p,start.actors[0].p)>1e-6);
    attack(approach,NAUTILUS_ATTACK_RELEASE);
    for(int i=0;i<100&&approach->attack_state().stage==NAUTILUS_ATTACK_APPROACH;++i)step(approach);
    CHECK(approach->attack_state().stage!=NAUTILUS_ATTACK_APPROACH);
    const auto stopped=approach->snapshot().actors[0].p;
    const double initial_gap=angular(start.actors[0].p,start.actors[1].p)*cfg.radius-1.5;
    CHECK(angular(start.actors[0].p,stopped)*cfg.radius<=initial_gap+.011);
    // 通过 F8 使用的调参接口扩大剑的范围，已在范围内的目标应直接进入出招准备。
    std::ifstream world(root/"templates/combat/weapons.yaml");
    std::string tuned,line;
    while(std::getline(world,line)){
        if(line.starts_with("        range_m: 2.0"))line="        range_m: 5";
        if(line.starts_with("        approach_distance_m: 1.5"))line="        approach_distance_m: 5";
        tuned+=line+"\n";
    }
    approach.pause();
    for(int i=0;i<100&&approach->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)step(approach);
    approach.apply_tuning(NAUTILUS_TUNING_WEAPONS,tuned.c_str(),false);
    CHECK(approach->submit_input(0,0,0,NAUTILUS_ATTACK_PRESS,start.actors[1].id)==0);
    step(approach);
    const auto ready=approach->attack_state();
    CHECK(ready.stage==NAUTILUS_ATTACK_PREPARE&&ready.debug.target_id==start.actors[1].id);
    CHECK(ready.debug.attack_range_m==5&&angular(stopped,approach->snapshot().actors[0].p)*cfg.radius<.001);
    LocalGame combo(root,42);equip_sword(combo);
    const auto initial_stamina=combo->player_attributes().stamina;
    attack(combo);
    auto s=combo->attack_state();
    CHECK(s.stage==NAUTILUS_ATTACK_WINDUP&&s.combo_step==1&&std::string_view(s.animation)=="sword_regular_a");
    CHECK(std::abs(combo->player_attributes().stamina-(initial_stamina-8))<.001);
    const auto serial=s.serial;
    // 前摇阶段提前点击就应缓存，而非丢弃；当前挥击仍完整执行。
    attack(combo);CHECK(combo->attack_state().buffered&&combo->attack_state().serial==serial);
    for(int i=0;i<100&&combo->attack_state().stage!=NAUTILUS_ATTACK_ACTIVE;++i)step(combo);
    CHECK(combo->attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    CHECK(combo->attack_state().cancel_actions==NAUTILUS_CANCEL_DODGE); // 当前有效阶段仍在前50%
    until_buffer(combo);attack(combo);CHECK(combo->attack_state().buffered==1);
    attack(combo);CHECK(combo->attack_state().buffered==1);
    until_combo(combo,2);s=combo->attack_state();
    CHECK(s.serial==serial+1&&std::string_view(s.action_id)=="sword_attack_02"&&std::string_view(s.animation)=="sword_regular_b");
    CHECK(std::abs(combo->player_attributes().stamina-(initial_stamina-16))<.001);
    // 第二段有效命中期间提前点击也能接到第三段。
    for(int i=0;i<100&&combo->attack_state().stage!=NAUTILUS_ATTACK_ACTIVE;++i)step(combo);
    CHECK(combo->attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    attack(combo);CHECK(combo->attack_state().buffered);until_combo(combo,3);s=combo->attack_state();
    CHECK(s.serial==serial+2&&std::string_view(s.animation)=="sword_regular_c");
    CHECK(std::abs(combo->player_attributes().stamina-(initial_stamina-28))<.001);
    for(int i=0;i<100&&combo->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)step(combo);
    CHECK(combo->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    const auto spent=combo->player_attributes().stamina;
    for(int i=0;i<50;++i)step(combo);
    CHECK(combo->player_attributes().stamina>spent);
    attack(combo);CHECK(combo->attack_state().combo_step==1);
    // 前摇可被闪避取消，旧攻击与已缓存输入一起取消，不返还体力。
    attack(combo);CHECK(combo->attack_state().buffered);
    const auto before=combo->player_attributes().stamina;
    CHECK(combo->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==0);step(combo);
    CHECK(combo->attack_state().stage==NAUTILUS_ATTACK_IDLE&&combo->snapshot().dodge_phase>=0&&!combo->attack_state().buffered);
    CHECK(std::abs(combo->player_attributes().stamina-(before-cfg.dodge_stamina))<.001);
    combo.pause();CHECK(!combo->attack_state().buffered&&combo->snapshot().dodge_phase<0);
    // 有效命中阶段但尚未到50%时可以打断；同一固定步攻击输入不能抢占闪避。
    LocalGame active_cancel(root,42);equip_sword(active_cancel);attack(active_cancel);
    for(int i=0;i<100&&active_cancel->attack_state().stage!=NAUTILUS_ATTACK_ACTIVE;++i)step(active_cancel);
    CHECK(active_cancel->attack_state().stage==NAUTILUS_ATTACK_ACTIVE);
    attack(active_cancel);CHECK(active_cancel->attack_state().buffered);
    const auto active_stamina=active_cancel->player_attributes().stamina;
    CHECK(active_cancel->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,no_target)==0);
    CHECK(active_cancel->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==0);step(active_cancel);
    CHECK(active_cancel->attack_state().stage==NAUTILUS_ATTACK_IDLE&&!active_cancel->attack_state().buffered);
    CHECK(active_cancel->snapshot().stance==NAUTILUS_DODGE);
    CHECK(std::abs(active_cancel->player_attributes().stamina-(active_stamina-cfg.dodge_stamina))<.001);
    // 提前多次按键只保存一次；上一段完成后下一个固定步启动，无空闲帧，无重复扣费。
    const auto first_cost=active_cancel->player_attributes().stamina;
    for(int i=0;i<3;++i){CHECK(active_cancel->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==0);step(active_cancel);}
    CHECK(std::abs(active_cancel->player_attributes().stamina-first_cost)<.001);
    double last=active_cancel->snapshot().dodge_phase;bool chained=false;
    for(int i=0;i<100;++i){
        step(active_cancel);const double phase=active_cancel->snapshot().dodge_phase;
        CHECK(phase>=0);
        if(phase<last){chained=true;break;}last=phase;
    }
    CHECK(chained&&std::abs(active_cancel->player_attributes().stamina-(first_cost-cfg.dodge_stamina))<.001);
    for(int i=0;i<100&&active_cancel->snapshot().dodge_phase>=0;++i)step(active_cancel);
    CHECK(active_cancel->snapshot().dodge_phase<0&&active_cancel->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    attack(active_cancel);CHECK(active_cancel->attack_state().combo_step==1);
    // 达到50%之后，闪避必须替换下一段攻击并等当前动作完整结束。
    LocalGame late(root,42);equip_sword(late);attack(late);attack(late);
    const auto late_serial=late->attack_state().serial;
    for(int i=0;i<100&&late->attack_state().elapsed_s+1e-9<late->attack_state().duration_s*.5;++i)step(late);
    CHECK(late->attack_state().serial==late_serial&&!(late->attack_state().cancel_actions&NAUTILUS_CANCEL_DODGE));
    CHECK(late->attack_state().buffered);
    const auto late_stamina=late->player_attributes().stamina;
    CHECK(late->submit_input(0,0,0,NAUTILUS_STEP_EVADE)==0);step(late);
    CHECK(late->attack_state().dodge_buffered&&!late->attack_state().buffered&&late->snapshot().dodge_phase<0);
    CHECK(late->attack_state().serial==late_serial);
    // 重复翻滚不能抢占已缓存的闪身，攻击也不能再插队。
    CHECK(late->submit_input(0,0,0,NAUTILUS_DODGE_FORWARD)==0);
    CHECK(late->submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,no_target)==0);step(late);
    CHECK(late->attack_state().dodge_buffered&&!late->attack_state().buffered&&late->snapshot().dodge_phase<0);
    CHECK(std::abs(late->player_attributes().stamina-late_stamina)<.001);
    for(int i=0;i<100&&late->snapshot().dodge_phase<0;++i)step(late);
    CHECK(late->snapshot().stance==NAUTILUS_STEP_DODGE&&late->attack_state().stage==NAUTILUS_ATTACK_IDLE&&!late->attack_state().dodge_buffered);
    CHECK(std::abs(late->player_attributes().stamina-(late_stamina-cfg.step_dodge_stamina))<.001);
    for(int i=0;i<100&&late->snapshot().dodge_phase>=0;++i)step(late);
    CHECK(late->snapshot().dodge_phase<0&&!late->attack_state().dodge_buffered);
    for(int i=0;i<30;++i)step(late);
    CHECK(late->snapshot().dodge_phase<0&&late->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    // 蓄力期间保持地面，释放才起跳；长短按对应不同初速度且满蓄力不自动起跳。
    LocalGame low(root,42),high(root,42),medium(root,42);
    CHECK(high->submit_input(0,0,NAUTILUS_INPUT_JUMP_HELD,0)==0);
    CHECK(medium->submit_input(0,0,NAUTILUS_INPUT_JUMP_HELD,0)==0);
    for(int i=0;i<6;++i){step(medium);CHECK(medium->snapshot().height==0);}
    CHECK(medium->attack_state().jump_charge_phase>0&&medium->attack_state().jump_charge_phase<1);
    for(int i=0;i<30;++i){step(high);CHECK(high->snapshot().height==0);}
    CHECK(high->attack_state().jump_charge_phase==1);
    CHECK(low->submit_input(0,0,0,NAUTILUS_JUMP)==0);
    CHECK(high->submit_input(0,0,0,NAUTILUS_JUMP)==0);
    CHECK(medium->submit_input(0,0,0,NAUTILUS_JUMP)==0);
    step(low);step(high);step(medium);
    CHECK(low->snapshot().height>0&&high->snapshot().height>low->snapshot().height);
    CHECK(high->attack_state().jump_charge_phase==0&&medium->attack_state().jump_charge_phase==0);
    double low_peak=low->snapshot().height,high_peak=high->snapshot().height,mid_peak=medium->snapshot().height;
    for(int i=0;i<100;++i){
        step(low);step(high);step(medium);
        low_peak=std::max(low_peak,low->snapshot().height);
        high_peak=std::max(high_peak,high->snapshot().height);
        mid_peak=std::max(mid_peak,medium->snapshot().height);
    }
    CHECK(high_peak>mid_peak&&mid_peak>low_peak&&low_peak>.1);
    CHECK(low->snapshot().height==0&&medium->snapshot().height==0&&high->snapshot().height==0);
    CHECK(std::abs(high_peak-cfg.jump_speed*cfg.jump_speed/(2*cfg.gravity))<.01);
    // 两次完整跳跃周期：下落时可以二跳，第三次按压不会改变轨迹，按到落地再松开也不会起跳。
    LocalGame double_jump(root,42);
    for(int cycle=0;cycle<2;++cycle){
        CHECK(double_jump->submit_input(0,0,0,NAUTILUS_JUMP)==0);
        double_jump.update(200);double_jump.update(100);
        const auto before=double_jump->snapshot().height;
        CHECK(double_jump->submit_input(0,0,NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS)==0);
        double_jump.update(200);
        CHECK(std::abs(double_jump->snapshot().height-before-cfg.jump_speed*.2+.5*cfg.gravity*.2*.2)<1e-6);
        CHECK(double_jump->submit_input(0,0,0,NAUTILUS_JUMP)==0);
        CHECK(double_jump->submit_input(0,0,NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS)==0);
        double_jump.update(200);
        CHECK(std::abs(double_jump->snapshot().height-before-cfg.jump_speed*.4+.5*cfg.gravity*.4*.4)<1e-6);
        for(int i=0;i<8;++i)double_jump.update(200);
        CHECK(double_jump->snapshot().height==0&&double_jump->attack_state().jump_charge_phase==0);
        CHECK(double_jump->submit_input(0,0,0,NAUTILUS_JUMP)==0);step(double_jump);
        CHECK(double_jump->snapshot().height==0);
    }
    // 移动蓄力不改变原有位移与冲刺模式。
    for(uint32_t flags:{0u,uint32_t(NAUTILUS_INPUT_SPRINT)}){
        LocalGame baseline(root,42),charging(root,42);
        CHECK(baseline->submit_input(1,0,flags,0)==0);
        CHECK(charging->submit_input(1,0,flags|NAUTILUS_INPUT_JUMP_HELD,0)==0);
        for(int i=0;i<10;++i){step(baseline);step(charging);}
        CHECK(charging->attack_state().jump_charge_phase>0&&charging->snapshot().height==0);
        CHECK(angular(baseline->snapshot().actors[0].p,charging->snapshot().actors[0].p)<1e-6);
        CHECK(baseline->snapshot().stance==charging->snapshot().stance);
    }
    // 暂停清空蓄力，旧蓄力不能带入下一次短跳。
    LocalGame cleared(root,42);CHECK(cleared->submit_input(0,0,NAUTILUS_INPUT_JUMP_HELD,0)==0);
    for(int i=0;i<20;++i)step(cleared);
    cleared.pause();
    CHECK(cleared->submit_input(0,0,0,NAUTILUS_JUMP)==0);step(cleared);
    CHECK(std::abs(cleared->snapshot().height-(cfg.jump_min_speed*.02-.5*cfg.gravity*.02*.02))<1e-8);
    // 前摇举盾取消；持续举盾计时不能每一帧重置完美格挡窗口。
    LocalGame guard(root,42);equip_sword(guard);attack(guard);
    CHECK(guard->submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==0);step(guard);
    CHECK(guard->attack_state().stage==NAUTILUS_ATTACK_IDLE&&guard->attack_state().player_action==NAUTILUS_PLAYER_GUARD);
    for(int i=0;i<20;++i)step(guard);
    CHECK(guard->attack_state().guard_age_s>cfg.perfect_guard_s);
    CHECK(guard->submit_input(0,0,0,0)==0);step(guard);
    CHECK(guard->attack_state().guard_age_s==0);
    // 重击入口独立于轻击连段，体力不足不能启动。
    LocalGame heavy(root,42);equip_sword(heavy);const auto heavy_initial=heavy->player_attributes().stamina;attack(heavy,NAUTILUS_HEAVY_ATTACK);
    CHECK(heavy->attack_state().heavy&&std::string_view(heavy->attack_state().action_id)=="sword_heavy");
    CHECK(std::abs(heavy->player_attributes().stamina-(heavy_initial-18))<.001);
    for(int i=0;i<6;++i){
        for(int n=0;n<100&&heavy->attack_state().stage!=NAUTILUS_ATTACK_IDLE;++n)step(heavy);
        attack(heavy,NAUTILUS_HEAVY_ATTACK);
    }
    CHECK(heavy->player_attributes().stamina>=0&&heavy->player_attributes().stamina<=heavy->player_attributes().max_stamina);
    LocalGame change(root,42);
    constexpr auto sword=NAUTILUS_GEAR_SWORD+1,axe=NAUTILUS_GEAR_AXE+1,bow=NAUTILUS_GEAR_BOW+1;
    CHECK(change->bind_quickslot(0,bow)==NAUTILUS_DENIED);
    equip_sword(change);
    CHECK(change->bind_quickslot(1,NAUTILUS_GEAR_SHIELD+1)==NAUTILUS_OK); // 两手装备都可绑定快捷栏
    CHECK(change->bind_quickslot(0,axe)==0&&change->bind_quickslot(1,bow)==0);
    CHECK(change->swap_quickslots(1,3)==0&&change->quickbar().slots[1]==0);
    attack(change,NAUTILUS_QUICKSLOT_2);
    CHECK(change->quickbar().phase<0&&change->quickbar().held==sword);
    attack(change,NAUTILUS_ATTACK_PRESS);
    attack(change,NAUTILUS_QUICKSLOT_1);
    attack(change,NAUTILUS_QUICKSLOT_4);
    CHECK(change->quickbar().pending==bow&&change->quickbar().phase<0);
    for(int i=0;i<20;++i)step(change);
    attack(change,NAUTILUS_ATTACK_RELEASE);
    bool old_heavy=false;
    for(int i=0;i<120&&change->quickbar().phase<0;++i){
        old_heavy|=std::string_view(change->attack_state().action_id)=="sword_heavy";
        CHECK(change->quickbar().held==sword);
        step(change);
    }
    CHECK(old_heavy&&change->quickbar().phase>=0);
    for(int i=0;i<30&&change->quickbar().phase>=0;++i){
        CHECK(change->quickbar().held==(change->quickbar().phase<.5?sword:bow));
        step(change);
    }
    CHECK(change->quickbar().held==bow&&change->quickbar().phase<0);
    attack(change);
    CHECK(std::string_view(change->attack_state().action_id)=="bow_light");

    LocalGame moving_switch(root,42);equip_sword(moving_switch);
    CHECK(moving_switch->bind_quickslot(2,bow)==0&&moving_switch->bind_quickslot(0,axe)==0);
    attack(moving_switch,NAUTILUS_STEP_EVADE);
    attack(moving_switch,NAUTILUS_QUICKSLOT_3);
    CHECK(moving_switch->quickbar().pending==bow&&moving_switch->quickbar().phase<0);
    for(int i=0;i<40&&moving_switch->quickbar().phase<0;++i)step(moving_switch);
    CHECK(moving_switch->quickbar().phase>=0);
    const auto before_switch=moving_switch->snapshot().actors[0].p;
    CHECK(moving_switch->submit_input(1,0,0,NAUTILUS_QUICKSLOT_1)==0);
    for(int i=0;i<20;++i)step(moving_switch);
    CHECK(moving_switch->quickbar().held==axe&&angular(before_switch,moving_switch->snapshot().actors[0].p)>.0001);
    CHECK(moving_switch->bind_quickslot(0,0)==0&&moving_switch->quickbar().held==axe);
    CHECK(moving_switch->submit_input(0,0,0,NAUTILUS_QUICKSLOT_3)==0);
    CHECK(moving_switch->submit_input(0,0,0,NAUTILUS_ATTACK_PRESS)==0);
    step(moving_switch);
    CHECK(moving_switch->quickbar().phase>0&&moving_switch->attack_state().stage==NAUTILUS_ATTACK_IDLE);
    return 0;
}
