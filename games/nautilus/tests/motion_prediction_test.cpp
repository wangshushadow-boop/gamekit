#include "building_ids.hpp"
#include "character_checks.hpp"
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
            check(nautilus_motion_scene_create(cfg.radius,cfg.gravity,game->terrain().data(),uint32_t(game->terrain().size()),
                  scenery.data(),uint32_t(scenery.size()),resources.data(),uint32_t(resources.size()),&raw)==NAUTILUS_INVALID_ARGUMENT&&!raw,
                  "reject invalid or duplicate resource identity");
        }
        resources[0].id=original;
        check(nautilus_motion_scene_create(cfg.radius,cfg.gravity,game->terrain().data(),uint32_t(game->terrain().size()),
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
              std::abs(combat.elapsed_s-predicted_combat.elapsed_s)<.00001&&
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
        check(nautilus_motion_scene_restore_actor(scene.get(),1,snapshot.c_str())==NAUTILUS_OK,"restore during approach");
    }
    void walk(Vec3 direction,int n){while(n--)step(direction,direction);}
    void idle(int n){while(n--)step();}
    void report(const char* name)const{
        std::cout<<name<<": LocalGame vs C ABI motion max error "<<max_error<<" m, mean prediction step "
                 <<total_us/steps<<" us, "<<steps<<" samples\n";
    }
};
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
int main(int argc,char** argv){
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
    attack.step({}, {},0,NAUTILUS_ATTACK_RELEASE);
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
    approach.idle(3);
    approach.report("locked target approach and restore");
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
}
