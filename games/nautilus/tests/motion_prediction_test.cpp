#include "building_ids.hpp"
#include "character_checks.hpp"
#include "nautilus/surface/actor_snapshot.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include "local_game.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/planet_geometry.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>

using namespace nautilus;
namespace {
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
double dist(Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
using Scene=std::unique_ptr<nautilus_motion_scene,decltype(&nautilus_motion_scene_destroy)>;
struct Comparison {
    LocalGame& game;
    const Config& cfg;
    uint64_t session,sequence=0;
    Scene scene{nullptr,nautilus_motion_scene_destroy};
    nautilus_motion_state predicted{};
    nautilus_actor_combat_frame predicted_combat{};
    Vec3 foot{};
    double max_error=0,total_us=0;
    unsigned steps=0;
    bool include_inactive=false;
    explicit Comparison(LocalGame& g,const std::filesystem::path& root,int warmup=15):game(g),cfg(g->movement_config()),session(g->primary_session()){
        game.enable_planet_physics();
        for(int i=0;i<warmup;++i)game.update(20);
        auto initial=game->player_motion(session).value();
        predicted=initial.state;foot=initial.foot;
        std::vector<nautilus_motion_obstacle> scenery,resources;
        for(auto& s:game->scenery())scenery.push_back({s.p,s.radius_m,s.kind,0});
        for(auto& r:game->resources())resources.push_back({r.p,game->resource_radius(r.kind),r.kind,r.id});
        nautilus_motion_scene* raw=nullptr;
        check(nautilus_motion_available()==1,"physics capability");
        check(resources.size()>1,"resource fixture");
        const auto original=resources[0].id;
        for(auto bad:{EntityId{0},resources[1].id,max_entity_id+1}){
            resources[0].id=bad;
            check(nautilus_motion_scene_create(cfg.radius,game->terrain().data(),uint32_t(game->terrain().size()),
                  scenery.data(),uint32_t(scenery.size()),resources.data(),uint32_t(resources.size()),&raw)==NAUTILUS_INVALID_ARGUMENT&&!raw,
                  "reject invalid or duplicate resource identity");
        }
        resources[0].id=original;
        check(nautilus_motion_scene_create(cfg.radius,game->terrain().data(),uint32_t(game->terrain().size()),
              scenery.data(),uint32_t(scenery.size()),resources.data(),uint32_t(resources.size()),&raw)==NAUTILUS_OK,"create scene");
        scene.reset(raw);
        const auto snapshot=game->player_view(session,false)->actor_simulation;
        check(nautilus_motion_scene_load_rules(scene.get(),root.string().c_str(),1)==NAUTILUS_OK,"load production prediction rules");
        check(nautilus_motion_scene_restore_actor(scene.get(),2,snapshot.c_str())==NAUTILUS_CONFIG_ERROR,"reject wrong rules revision");
        check(nautilus_motion_scene_restore_actor(scene.get(),1,snapshot.c_str())==NAUTILUS_OK,"restore complete actor state");
        // 损坏的校正不能替换现有行。后续逐步与权威结果比对，验证原副本仍可使用。
        auto damaged=snapshot;
        const auto id=damaged.find(' ')+1;
        damaged.replace(id,damaged.find(' ',id)-id,std::to_string(max_entity_id+1));
        check(nautilus_motion_scene_restore_actor(scene.get(),1,damaged.c_str())==NAUTILUS_CONFIG_ERROR,"reject invalid projection identity");
    }
    void sync_colliders(){
        std::vector<nautilus_motion_obstacle> buildings;
        for(auto& b:game->buildings())buildings.push_back({b.p,game->building_radius(b.kind),b.kind,b.id});
        std::vector<nautilus_actor> actors;
        std::vector<std::pair<ActorId,ActorId>> targets;
        std::vector<nautilus_motion_collider> all,others;
        game->network_actors(actors,targets,&all);
        const auto self=game->player_motion(session)->id;
        for(size_t i=0;i<actors.size();++i){
            // 完整快照含自身。重叠的休息者和自身都不能参与扫掠，顺序也不应影响结果。
            if(include_inactive&&actors[i].id==self){
                others.push_back(all[i]);
                auto resting=all[i];
                resting.id=max_entity_id;
                resting.mode=NAUTILUS_REST;
                others.push_back(resting);
            }
            if(actors[i].id!=self&&actors[i].hp>0){
                all[i].attackable=uint32_t(game->can_attack_actor(self,actors[i].id));
                others.push_back(all[i]);
            }
        }
        if(include_inactive&&steps%2)std::reverse(others.begin(),others.end());
        std::vector<uint8_t> cooldowns;
        for(const auto& row:game->resources())cooldowns.push_back(uint8_t(row.ready>0));
        check(nautilus_motion_scene_world(scene.get(),buildings.data(),uint32_t(buildings.size()),others.data(),uint32_t(others.size()),
            cooldowns.data(),uint32_t(cooldowns.size()))==NAUTILUS_OK,"world sample");
    }
    void step(Vec3 move={},Vec3 facing={},uint32_t flags=0,uint32_t action=0,uint64_t target=0){
        sync_colliders();
        check(game->submit_player(session,++sequence,move,facing,flags,action,target)==NAUTILUS_OK,"submit actual LocalGame input");
        check(nautilus_motion_scene_actor_input(scene.get(),move,facing,flags,action,target,0,1)==NAUTILUS_OK,"submit same prediction input");
        const auto revision=game->inventory_revision();
        const auto before=game->player_motion(session)->state;
        const auto begin=std::chrono::steady_clock::now();
        check(nautilus_motion_scene_actor_step(scene.get(),&predicted,&predicted_combat)==NAUTILUS_OK,"shared actor prediction step");
        foot=predicted_combat.world_origin;
        total_us+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
        check(game->inventory_revision()==revision&&dist(game->player_motion(session)->state.p,before.p)<1e-12,
              "prediction mutated authority");
        game.update(20);
        const auto a=game->player_motion(session).value();
        ++steps;
        const double error=dist(foot,a.foot);
        max_error=std::max(max_error,error);
        if(error>.015||dist(a.state.p,predicted.p)*cfg.radius>.015||dist(a.state.f,predicted.f)>.004||
           std::abs(a.state.support_offset_m-predicted.support_offset_m)>.015||
           std::abs(a.state.height_m-predicted.height_m)>.015||
           std::abs(a.state.vertical_speed_mps-predicted.vertical_speed_mps)>.001||
           std::abs(a.state.jump_charge_s-predicted.jump_charge_s)>.00001||
           a.state.air_jump_ready!=predicted.air_jump_ready||a.state.air_jump_press!=predicted.air_jump_press){
            std::cerr<<"LocalGame vs C ABI step "<<steps<<" command "<<action<<" position error "<<error
                     <<" height "<<a.state.height_m<<"/"<<predicted.height_m
                     <<" support "<<a.state.support_offset_m<<"/"<<predicted.support_offset_m
                     <<" velocity "<<a.state.vertical_speed_mps<<"/"<<predicted.vertical_speed_mps
                     <<" charge "<<a.state.jump_charge_s<<"/"<<predicted.jump_charge_s<<"\n";
            throw std::runtime_error("authoritative LocalGame/prediction mismatch");
        }
        const auto combat=game->attack_state();
        check(combat.stage==predicted_combat.stage&&combat.serial==predicted_combat.serial&&
              combat.combo_step==predicted_combat.combo_step&&combat.buffered==predicted_combat.buffered&&
              combat.heavy==predicted_combat.heavy&&combat.gear==predicted_combat.gear&&
              std::string_view(combat.animation)==predicted_combat.animation&&
              std::abs(combat.elapsed_s-predicted_combat.elapsed_s)<.00001&&
              std::abs(combat.attack_prepare_fraction-predicted_combat.prepare)<.00001&&
              std::abs(combat.attack_charge_phase-predicted_combat.charge)<.00001,"shared attack state mismatch");
        const bool active=predicted.dodge_command&&predicted.dodge_elapsed_s+1e-9<predicted.dodge_duration_s;
        check(bool(a.state.dodge_command)==active,"dodge activity mismatch");
        if(active)check(a.state.dodge_command==predicted.dodge_command&&
            std::abs(a.state.dodge_elapsed_s-predicted.dodge_elapsed_s)<.00001&&
            std::abs(a.state.dodge_distance_m-predicted.dodge_distance_m)<.00001&&
            dist(a.state.dodge_direction,predicted.dodge_direction)<.004,"dodge state mismatch");
    }
    void restore(){
        const auto snapshot=game->player_view(session,false)->actor_simulation;
        check(nautilus_motion_scene_restore_actor(scene.get(),1,snapshot.c_str())==NAUTILUS_OK,"restore actor during action");
    }
    void walk(Vec3 direction,int n){while(n--)step(direction,direction);}
    void idle(int n){while(n--)step();}
    void report(const char* name)const{
        std::cout<<name<<": LocalGame vs C ABI motion max error "<<max_error<<" m, mean prediction step "
                 <<total_us/steps<<" us, "<<steps<<" samples\n";
    }
};
void check_combo(Comparison& c){
    // 第一击已松开，下一击还按着。以此权威帧为起点，整段重放不得重复消费输入。
    c.step({},{},0,NAUTILUS_ATTACK_PRESS,UINT64_MAX);
    c.step({},{},0,NAUTILUS_ATTACK_RELEASE);
    c.step({},{},0,NAUTILUS_ATTACK_PRESS);
    check(c.predicted_combat.stage==NAUTILUS_ATTACK_PREPARE,"second press interrupted preparation");
    const auto confirmed=c.game->player_view(c.session,false)->actor_simulation;
    struct Tick {uint32_t action;uint64_t target;nautilus_actor_combat_frame frame;};
    std::vector<Tick> history;
    const auto step=[&](uint32_t action=0,uint64_t target=0){
        c.step({},{},0,action,target);
        history.push_back({action,target,c.predicted_combat});
    };
    step(NAUTILUS_ATTACK_RELEASE);
    check(c.predicted_combat.buffered&&c.predicted_combat.combo_step==1,"early second release buffered");
    step(NAUTILUS_PRIMARY_ACTION,UINT64_MAX);
    const auto rejected=c.game->player_view(c.session,false)->action_results;
    check(rejected.size()==1&&rejected.front().decision==NAUTILUS_ACTION_REJECTED,"occupied buffer rejects duplicate");
    for(uint32_t next:{2u,3u}){
        for(int n=0;n<60&&c.predicted_combat.combo_step!=next;++n)step();
        check(c.predicted_combat.combo_step==next&&!c.predicted_combat.buffered&&
              c.predicted_combat.stage==NAUTILUS_ATTACK_WINDUP,"buffered attack starts once");
        if(next==2){
            step(NAUTILUS_PRIMARY_ACTION,UINT64_MAX);
            check(c.predicted_combat.buffered,"queue third strike");
            c.restore();
        }
    }
    for(int n=0;n<60&&c.predicted_combat.stage;++n)step();
    check(!c.predicted_combat.stage&&!c.predicted_combat.buffered,"combo ends without extra strike");
    const auto authority=c.game->player_view(c.session,false)->actor_simulation;
    for(int replay=0;replay<2;++replay){
        check(nautilus_motion_scene_restore_actor(c.scene.get(),1,confirmed.c_str())==NAUTILUS_OK,"rewind early combo");
        for(const auto& tick:history){
            check(nautilus_motion_scene_actor_input(c.scene.get(),{},{},0,tick.action,tick.target,0,1)==NAUTILUS_OK,"replay combo input");
            nautilus_motion_state motion{};
            nautilus_actor_combat_frame actual{};
            check(nautilus_motion_scene_actor_step(c.scene.get(),&motion,&actual)==NAUTILUS_OK,"replay combo step");
            const auto& expected=tick.frame;
            check(actual.stage==expected.stage&&actual.serial==expected.serial&&actual.elapsed_s==expected.elapsed_s&&
                  actual.combo_step==expected.combo_step&&actual.buffered==expected.buffered&&actual.heavy==expected.heavy&&
                  std::string_view(actual.animation)==expected.animation,"combo diverged on replay");
        }
    }
    check(c.game->player_view(c.session,false)->actor_simulation==authority,"combo replay mutated authority");
    // 前半段闪避必须同时取消攻击和缓冲。恢复后不得再启动旧连段。
    c.step({},{},0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX);
    c.step({},{},0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX);
    check(c.predicted_combat.buffered,"interrupt fixture has queued attack");
    c.step({},{},0,NAUTILUS_STEP_EVADE);
    check(c.predicted.dodge_command==NAUTILUS_STEP_EVADE&&!c.predicted_combat.stage&&!c.predicted_combat.buffered,"evade interrupts combo");
    c.restore();
    c.idle(45);
    check(!c.predicted_combat.stage&&!c.predicted_combat.buffered,"interrupted combo stays cancelled");
    std::cout<<"three-hit combo, two replays of "<<history.size()<<" ticks, evade interrupt OK\n";
}
void check_equipment(Comparison& c){
    uint64_t tool=0;
    for(const auto& item:c.game->player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_tool")tool=item.id;
    check(tool&&c.game->switch_player_item(c.session,++c.sequence,tool)==NAUTILUS_OK,"queue tool");
    check(nautilus_motion_scene_actor_input(c.scene.get(),{},{},0,0,0,tool,0)==NAUTILUS_OK,"predict tool");
    std::vector<nautilus_actor_combat_frame> rows(c.game->combat_actor_count());
    for(int tick=0;tick<20;++tick){
        c.step();
        c.game->read_combat_actors(rows);
        const auto row=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return r.id==c.predicted_combat.id;});
        check(row!=rows.end()&&row->switch_phase==c.predicted_combat.switch_phase&&
              row->gears[NAUTILUS_SLOT_MAIN_HAND]==c.predicted_combat.gears[NAUTILUS_SLOT_MAIN_HAND],"switch midpoint mismatch");
        if(tick==3)c.restore();
    }
    check(c.predicted_combat.switch_phase<0&&c.predicted_combat.gears[NAUTILUS_SLOT_MAIN_HAND]==NAUTILUS_GEAR_TOOL+1,"tool equipped");
    c.step({},{},0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX);
    check(c.predicted_combat.gear==NAUTILUS_GEAR_TOOL+1,"attack uses new item");
    c.idle(35);
    const auto before=c.game->inventory_revision();
    constexpr uint64_t missing=123456789;
    check(nautilus_motion_scene_actor_input(c.scene.get(),{},{},0,0,0,missing,0)==NAUTILUS_OK,"queue unknown equipment");
    c.step();
    nautilus_action_result result{};
    uint32_t count=0;
    check(nautilus_motion_scene_actor_results(c.scene.get(),&result,1,&count)==NAUTILUS_OK&&count==1&&
          result.target==missing&&result.decision==NAUTILUS_ACTION_PENDING&&c.predicted_combat.switch_phase<0&&
          c.game->inventory_revision()==before,"unknown equipment awaits authority");
}
void check_building_collision(LocalGame& home,const char* root){
    // 建筑变化和台阶使用正式场景，不再构造另一份假的权威世界。
    home.grant_starter_items();
    Comparison h(home,root);
    check(home->place_building(test_buildings::bench,0)==NAUTILUS_PLACED,"place bench");
    h.walk({0,0,-1},60);
    check(h.foot.z>-2.2,"bench must block");
    const auto blocked=h.predicted.p;
    h.walk({0,0,-1},1);
    check(std::abs(blocked.z-h.predicted.p.z)*h.cfg.radius<.0005,"wall must report blocked motion");
    check(home->remove_building(home->buildings().front().id)==NAUTILUS_REMOVED,"remove bench");
    h.walk({0,0,-1},130);
    check(h.foot.z<-4&&h.foot.z>-8.4&&h.foot.y>h.cfg.radius+.3,"home stairs");
    h.report("buildings and stairs");
}
}
int main(int argc,char** argv) try{
    if(argc!=3)return 1;
    if(std::string_view(argv[2])=="collision"){
        LocalGame home(argv[1],42);check_building_collision(home,argv[1]);return 0;
    }
    LocalGame g(argv[1],42);
    g.grant_starter_items();
    Comparison c(g,argv[1]);
    // 同一采集请求反复校正、重放，只能得到待确认回执，不得改变权威资产。
    const auto original=g.capture_player();
    const auto version=g->inventory_revision();
    const auto initial=g->player_view(c.session,false)->actor_simulation;
    c.sync_colliders();
    for(int i=0;i<2;++i){
        check(nautilus_motion_scene_actor_input(c.scene.get(),{},{},0,NAUTILUS_GATHER_WOOD,0,0,1)==NAUTILUS_OK,"predict gathering");
        nautilus_motion_state body{};
        nautilus_actor_combat_frame combat{};
        check(nautilus_motion_scene_actor_step(c.scene.get(),&body,&combat)==NAUTILUS_OK,"replay gathering");
        nautilus_action_result result{};
        uint32_t count=0;
        check(nautilus_motion_scene_actor_results(c.scene.get(),&result,1,&count)==NAUTILUS_OK&&count==1&&
            result.command==NAUTILUS_GATHER_WOOD&&result.decision==NAUTILUS_ACTION_PENDING,"prediction awaits authority");
        test::same_assets(original,g.capture_player());
        check(g->inventory_revision()==version&&g->player_view(c.session,false)->actor_simulation==initial,"unchanged authority");
        c.restore();
    }
    // 真实 LocalGame 接收按键并推进完整动作系统；预测从初始权威状态起独立累计，不逐步校正。
    c.walk({1,0,0},15);
    for(int i=0;i<5;++i)c.step({0,0,-1},{0,0,-1},NAUTILUS_INPUT_SPRINT,0);
    for(int i=0;i<5;++i)c.step({-1,0,0},{-1,0,0},NAUTILUS_INPUT_CROUCH,0);
    c.idle(10);
    c.step({},{},NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS);
    for(int i=0;i<30;++i)c.step({},{},NAUTILUS_INPUT_JUMP_HELD);
    check(c.predicted.jump_charge_s>=c.cfg.jump_hold_max_s-.001,"charged jump");
    c.step({},{},0,NAUTILUS_JUMP);
    c.idle(7);
    check(c.predicted.height_m>.1&&c.predicted.air_jump_ready,"first jump");
    c.step({},{},NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS);
    check(!c.predicted.air_jump_ready,"air jump consumed");
    c.step({},{},0,NAUTILUS_JUMP);
    c.idle(100);
    check(c.predicted.height_m==0,"landing");
    c.step({-1,0,0},{},0,NAUTILUS_STEP_EVADE);
    c.idle(35);
    c.step({1,0,0},{},0,NAUTILUS_DODGE_FORWARD);
    c.idle(45);
    // 静止转向与侧移必须同样经过共享固定步，不能由客户端另算朝向。
    c.step({}, {0,0,1});
    c.step({}, {0,0,-1});
    for(int i=0;i<5;++i)c.step({1,0,0},{0,0,-1});
    c.report("locomotion");
    // 完整 LocalGame 与预测端使用同一 ActionSystem，不再由测试人工指定 stance/admitted。
    LocalGame combat(argv[1],42);combat.grant_starter_items();
    bool equipped=false;
    for(const auto& item:combat->player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_sword"){
        equipped=item.slot==NAUTILUS_SLOT_MAIN_HAND||combat->equip_item(item.id)==NAUTILUS_OK;break;
    }
    check(equipped,"equip sword");
    Comparison attack(combat,argv[1]);
    attack.step({}, {},0,NAUTILUS_ATTACK_PRESS,UINT64_MAX);
    check(attack.predicted_combat.stage==NAUTILUS_ATTACK_PREPARE,"attack prepare");
    attack.idle(35);
    check(attack.predicted_combat.heavy,"charged preview");
    attack.restore();
    attack.step({}, {},0,NAUTILUS_ATTACK_RELEASE);
    check(attack.predicted_combat.heavy,"charged strike");
    attack.idle(70);
    check(attack.predicted_combat.stage==NAUTILUS_ATTACK_IDLE,"attack finished");
    // 完整命令必须进入两端固定步；权威拒绝未知实例，预测返回待确认，均不启动动作。
    constexpr uint64_t unknown=123456789;
    attack.step({}, {},0,NAUTILUS_ATTACK_PRESS,unknown);
    uint32_t count=0;
    check(nautilus_motion_scene_actor_results(attack.scene.get(),nullptr,0,&count)==NAUTILUS_OK&&count==1,"prediction request count");
    nautilus_action_result outcome{};
    check(nautilus_motion_scene_actor_results(attack.scene.get(),&outcome,1,&count)==NAUTILUS_OK&&
        outcome.target==unknown&&outcome.decision==NAUTILUS_ACTION_PENDING,"prediction pending result");
    const auto confirmed=combat->player_view(attack.session,false)->action_results;
    check(confirmed.size()==1&&confirmed[0].target==unknown&&confirmed[0].decision==NAUTILUS_ACTION_REJECTED,"authority rejects unknown instance");
    check(attack.predicted_combat.stage==NAUTILUS_ATTACK_IDLE,"unknown command polluted action");
    check_combo(attack);
    check_equipment(attack);
    attack.report("shared action lifecycle");
    // 确定性敌对场景：锁定真实敌人，使用正式服务器与 C ABI 预测各自的 Jolt 世界。
    LocalGame duel(argv[2],42);duel.grant_starter_items();
    for(const auto& item:duel->player_inventory().items)if(std::string_view(item.definition_id)=="nautilus_sword"){
        check(item.slot==NAUTILUS_SLOT_MAIN_HAND||duel->equip_item(item.id)==NAUTILUS_OK,"duel sword");break;
    }
    const auto initial_duel=duel->snapshot();
    const auto& cfg=duel->movement_config();
    std::vector<double> obstacles;
    const auto add_obstacle=[&](Vec3 up,double radius){
        const auto center=scale(up,cfg.radius);
        obstacles.insert(obstacles.end(),{center.x,center.y,center.z,radius});
    };
    for(const auto& s:duel->scenery())add_obstacle(s.p,s.radius_m);
    for(const auto& s:duel->resources())add_obstacle(s.p,duel->resource_radius(s.kind));
    for(const auto& b:duel->buildings())add_obstacle(b.p,duel->building_radius(b.kind));
    // 选择确定性无遮挡的真实地形站位，不覆盖生产空间查询或碰撞端口。
    size_t enemy_index=0;
    auto start_player=duel.capture_player();
    for(size_t k=1;k<initial_duel.actors.size()&&!enemy_index;++k){
        const auto& enemy=initial_duel.actors[k];
        if(!duel->can_attack_actor(initial_duel.actors[0].id,enemy.id))continue;
        for(int angle=0;angle<32;++angle){
            Pose source{enemy.p,toward(enemy.p,Pose{}.p)};
            turn(source,angle*2.*std::numbers::pi/32.);
            advance(source,4./cfg.radius);
            if(std::abs(terrain_height(duel->terrain(),cfg.radius,source.p)-
                        terrain_height(duel->terrain(),cfg.radius,enemy.p))>.5)continue;
            if(surface_segment_blocked(scale(source.p,cfg.radius),scale(enemy.p,cfg.radius),obstacles,cfg.radius,.5,false))continue;
            start_player.p=source.p;start_player.f=toward(source.p,enemy.p);start_player.motion={};
            enemy_index=k;break;
        }
    }
    check(enemy_index!=0,"unobstructed hostile approach fixture");
    LocalGame relocated(argv[2],42); // 恢复只接受未推进且未发放初始物资的候选会话
    check(relocated.restore_player_and_planet(start_player,duel->capture_planet(0)),"restore approach position");
    Comparison approach(relocated,argv[2],1);
    const auto enemy=relocated->snapshot().actors[enemy_index];
    check(relocated->can_attack_actor(relocated->player_motion(approach.session)->id,enemy.id),"hostile fixture");
    const auto start=approach.foot;
    approach.step({}, {},0,NAUTILUS_ATTACK_PRESS,enemy.id);
    check(approach.predicted_combat.stage==NAUTILUS_ATTACK_APPROACH,"locked target enters approach");
    check(dist(start,approach.foot)>.001,"approach actually moves");
    approach.restore();
    approach.step({},{},0,NAUTILUS_ATTACK_RELEASE);
    approach.step({},{},0,NAUTILUS_ATTACK_PRESS,UINT64_MAX);
    // 下一击选择原地挥击，不能把仍在接敌的第一击改成无目标攻击。
    AbilitySystem abilities;abilities.load(argv[2]);
    WeaponSystem weapons;weapons.load(argv[2],abilities);
    const auto geometry=CombatGeometry::load(argv[2]);
    const SurfacePredictionRules rules{approach.cfg,weapons,abilities,geometry,load_action_policies(argv[2]),load_status_rules(argv[2]),{}};
    auto state=decode_surface_actor_snapshot(relocated->player_view(approach.session,false)->actor_simulation,rules);
    check(state&&state->actor.combat->attack_press_target_==UINT64_MAX&&
          state->actor.combat->preparation_target()==enemy.id,"released target survives second press and restore");
    state->actor.combat->attack_released_target_=max_entity_id+1;
    check(!state->valid(),"reject invalid released target");
    approach.restore();
    approach.step({},{},0,NAUTILUS_ATTACK_RELEASE);
    check(approach.predicted_combat.buffered,"second input buffered while approaching");
    approach.report("locked target approach and restore");

    // 权威独自结算怪物命中。正在出招的预测副本收到快照后，从硬直和击退的剩余量继续。
    LocalGame struck(argv[2],42);
    const auto hunter=initial_duel.actors[2];
    Pose victim{hunter.p,hunter.f};
    turn(victim,-std::numbers::pi/6.);
    advance(victim,4./cfg.radius);
    auto visitor=duel.capture_player();
    visitor.p=victim.p;visitor.f=victim.f;
    check(struck.restore_player_and_planet(visitor,duel->capture_planet(0)),"restore reaction fixture");
    Comparison reaction(struck,argv[2],1);
    struck.set_time(1234);
    reaction.step({},{},0,NAUTILUS_ATTACK_PRESS,UINT64_MAX);
    check(reaction.predicted_combat.stage!=0,"reaction fixture active");
    std::array<nautilus_impact,256> impacts{};
    bool hit=false;
    for(int tick=0;tick<400&&!hit;++tick){
        struck.update(20);
        for(uint32_t i=0,n=struck->read_impacts(impacts);i<n;++i)
            if(impacts[i].target_id==struck->player_motion(reaction.session)->id){
                check(impacts[i].tick==struck->player_view(reaction.session,false)->tick,"impact uses scene tick");
                hit=true;
            }
    }
    check(hit,"authoritative NPC hit");
    const auto interrupted=decode_surface_actor_snapshot(struck->player_view(reaction.session,false)->actor_simulation,rules);
    check(interrupted&&interrupted->actor.reaction.staggered()&&interrupted->actor.reaction.push.push_remaining_s>0,
          "authoritative reaction includes stun and knockback");
    reaction.restore();
    reaction.idle(2);
    check(!reaction.predicted_combat.stage&&!reaction.predicted_combat.buffered,"correction discarded predicted attack");
    reaction.restore();
    reaction.idle(12);
    check(struck->read_impacts(impacts)==0,"correction did not repeat hit");
    reaction.report("confirmed hit and knockback");
    // 延迟可靠动作不得把已提交的连续运动覆盖。
    check(g->submit_player(c.session,++c.sequence,{0,0,-1},{0,0,-1},0,0)==NAUTILUS_OK,"new movement");
    check(g->submit_player(c.session,++c.sequence,{1,0,0},{1,0,0},0,NAUTILUS_JUMP_PRESS,0,false)==NAUTILUS_OK,"late reliable action");
    check(dist(g->player_motion(c.session)->movement,{0,0,-1})<1e-8,"late action overwrote movement");
    LocalGame home(argv[1],42);
    check_building_collision(home,argv[1]);
    LocalGame multi(argv[1],42);
    Comparison m(multi,argv[1]);
    m.include_inactive=true;
    const auto guest=multi.create_test_player(2);
    check(guest!=0,"join");
    m.idle(2);
    const auto guest_pose=multi->player_motion(guest)->pose.p;
    const auto direction=toward(multi->player_motion(m.session)->pose.p,guest_pose);
    m.walk(direction,25);
    const auto stopped=m.foot;
    check(multi.remove_test_player(guest),"leave");
    m.walk(direction,25);
    check(dist(stopped,m.foot)>.1,"offline collider not removed");
    m.report("online/offline");
    auto saved=home->capture_planet(1);auto player=home.capture_player();
    player.p={.6,-.8,0};player.f={0,0,1};player.motion={};
    LocalGame south(argv[1],42);
    check(south.restore_player_and_planet(player,saved),"south restore");
    Comparison s(south,argv[1]);
    s.walk({0,0,1},30);
    s.step({},{},0,NAUTILUS_JUMP);
    s.idle(90);
    s.report("southern slope");
}catch(const std::exception& e){
    std::cerr<<e.what()<<'\n';
    return 1;
}
