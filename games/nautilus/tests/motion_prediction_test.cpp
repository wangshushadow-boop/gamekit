#include "nautilus/nautilus_game.hpp"
#include "nautilus/actor/motion_controller.hpp"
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
    Game& game;
    const Config& cfg;
    uint64_t session,sequence=0;
    Scene scene{nullptr,nautilus_motion_scene_destroy};
    nautilus_motion_state predicted{};
    Vec3 foot{};
    double radius=0,height=0,max_error=0,total_us=0;
    unsigned steps=0;
    explicit Comparison(Game& g):game(g),cfg(g.movement_config()),session(g.primary_session()){
        game.enable_planet_physics();
        for(int i=0;i<15;++i)game.update(20);
        auto initial=game.player_motion(session).value();
        predicted=initial.state;foot=initial.foot;
        std::vector<nautilus_motion_obstacle> scenery,resources;
        for(auto& s:game.scenery())scenery.push_back({s.p,s.radius_m,s.kind});
        for(auto& r:game.resources())resources.push_back({r.p,game.resource_radius(r.kind),r.kind});
        nautilus_motion_scene* raw=nullptr;
        check(nautilus_motion_available()==1,"physics capability");
        check(nautilus_motion_scene_create(cfg.radius,cfg.gravity,game.terrain().data(),uint32_t(game.terrain().size()),
              scenery.data(),uint32_t(scenery.size()),resources.data(),uint32_t(resources.size()),&raw)==NAUTILUS_OK,"create scene");
        scene.reset(raw);
    }
    void sync_colliders(){
        std::vector<nautilus_motion_obstacle> buildings;
        for(auto& b:game.buildings())buildings.push_back({b.p,game.building_radius(b.kind),b.kind});
        check(nautilus_motion_scene_buildings(scene.get(),buildings.data(),uint32_t(buildings.size()))==NAUTILUS_OK,"buildings");
        std::vector<nautilus_actor> actors;
        std::vector<std::pair<ActorId,ActorId>> targets;
        std::vector<nautilus_motion_collider> all,others;
        game.network_actors(actors,targets,&all);
        const auto self=game.player_motion(session)->id;
        for(size_t i=0;i<actors.size();++i){
            if(actors[i].id==self){radius=all[i].radius;height=all[i].height;}
            else if(actors[i].hp>0)others.push_back(all[i]);
        }
        check(radius>0&&height>0,"player collider");
        check(nautilus_motion_scene_actors(scene.get(),others.data(),uint32_t(others.size()))==NAUTILUS_OK,"actors");
    }
    void step(Vec3 move={},Vec3 facing={},uint32_t flags=0,uint32_t action=0,
              uint32_t stance=NAUTILUS_WALK,bool admitted=true){
        sync_colliders();
        const auto before=game.player_motion(session).value();
        const auto speed=game.player_attributes().movement_speed_mps;
        check(game.submit_player(session,++sequence,move,facing,flags,action)==NAUTILUS_OK,"submit actual Game input");
        if(action){
            const bool evade=action==NAUTILUS_STEP_EVADE;
            const nautilus_motion_action cmd{action,uint32_t(admitted),move,cfg.jump_hold_max_s,cfg.jump_min_speed,
                cfg.jump_speed,evade?cfg.step_dodge_duration_s:cfg.dodge_duration_s,
                evade?cfg.step_dodge_distance_m:cfg.dodge_distance_m,sequence};
            check(nautilus_motion_scene_action(&predicted,&cmd)==NAUTILUS_OK,"prediction action");
        }
        const nautilus_motion_input input{move,facing,speed,cfg.sprint_speed,cfg.crouch_speed,before.movement_scale,
            cfg.jump_hold_max_s,stance,0,uint32_t(bool(flags&NAUTILUS_INPUT_JUMP_HELD)),uint32_t(before.blocked)};
        const auto begin=std::chrono::steady_clock::now();
        check(nautilus_motion_scene_step(scene.get(),&predicted,radius,height,&input,cfg.dodge_curve.data(),
               uint32_t(cfg.dodge_curve.size()),&foot)==NAUTILUS_OK,"prediction step");
        total_us+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
        game.update(20);
        const auto a=game.player_motion(session).value();
        ++steps;
        const double error=dist(foot,a.foot);
        max_error=std::max(max_error,error);
        if(error>.015||dist(a.state.f,predicted.f)>.004||
           std::abs(a.state.height_m-predicted.height_m)>.015||
           std::abs(a.state.vertical_speed_mps-predicted.vertical_speed_mps)>.001||
           std::abs(a.state.jump_charge_s-predicted.jump_charge_s)>.00001||
           a.state.air_jump_ready!=predicted.air_jump_ready||a.state.air_jump_press!=predicted.air_jump_press){
            std::cerr<<"Game vs C ABI step "<<steps<<" command "<<action<<" position error "<<error
                     <<" height "<<a.state.height_m<<"/"<<predicted.height_m
                     <<" velocity "<<a.state.vertical_speed_mps<<"/"<<predicted.vertical_speed_mps
                     <<" charge "<<a.state.jump_charge_s<<"/"<<predicted.jump_charge_s<<"\n";
            throw std::runtime_error("authoritative Game/prediction mismatch");
        }
        const bool active=predicted.dodge_command&&predicted.dodge_elapsed_s+1e-9<predicted.dodge_duration_s;
        check(bool(a.state.dodge_command)==active,"dodge activity mismatch");
        if(active)check(a.state.dodge_command==predicted.dodge_command&&
            std::abs(a.state.dodge_elapsed_s-predicted.dodge_elapsed_s)<.00001&&
            dist(a.state.dodge_direction,predicted.dodge_direction)<.004,"dodge state mismatch");
    }
    void walk(Vec3 direction,int n){while(n--)step(direction,direction);}
    void idle(int n){while(n--)step();}
    void report(const char* name)const{
        std::cout<<name<<": Game vs C ABI motion max error "<<max_error<<" m, mean prediction step "
                 <<total_us/steps<<" us, "<<steps<<" samples\n";
    }
};
}
int main(int argc,char** argv){
    if(argc!=2)return 1;
    Game g(argv[1],42);
    g.grant_starter_items();
    Comparison c(g);
    // 真实 Game 接收按键并推进完整动作系统；预测从初始权威状态起独立累计，不逐步校正。
    c.walk({1,0,0},15);
    for(int i=0;i<5;++i)c.step({0,0,-1},{0,0,-1},NAUTILUS_INPUT_SPRINT,0,NAUTILUS_SPRINT);
    for(int i=0;i<5;++i)c.step({-1,0,0},{-1,0,0},NAUTILUS_INPUT_CROUCH,0,NAUTILUS_CROUCH);
    c.idle(10);
    c.step({},{},NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS);
    for(int i=0;i<30;++i)c.step({},{},NAUTILUS_INPUT_JUMP_HELD);
    check(c.predicted.jump_charge_s>=c.cfg.jump_hold_max_s-.001,"charged jump");
    c.step({},{},0,NAUTILUS_JUMP);
    c.idle(7);
    check(c.predicted.height_m>.1&&c.predicted.air_jump_ready,"first jump");
    c.step({},{},NAUTILUS_INPUT_JUMP_HELD,NAUTILUS_JUMP_PRESS);
    check(!c.predicted.air_jump_ready,"air jump consumed");
    c.step({},{},0,NAUTILUS_JUMP,NAUTILUS_WALK,false);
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
    // 延迟可靠动作不得把已提交的连续运动覆盖。
    check(g.submit_player(c.session,++c.sequence,{0,0,-1},{0,0,-1},0,0)==NAUTILUS_OK,"new movement");
    check(g.submit_player(c.session,++c.sequence,{1,0,0},{1,0,0},0,NAUTILUS_JUMP_PRESS,0,false)==NAUTILUS_OK,"late reliable action");
    check(dist(g.player_motion(c.session)->movement,{0,0,-1})<1e-8,"late action overwrote movement");
    // 建筑变化和台阶使用正式场景，不再构造另一份假的权威世界。
    Game home(argv[1],42);
    home.grant_starter_items();
    Comparison h(home);
    check(home.place_building(NAUTILUS_BENCH,0)==NAUTILUS_PLACED,"place bench");
    h.walk({0,0,-1},60);
    check(h.foot.z>-2.2,"bench must block");
    check(home.remove_building(home.buildings().front().id)==NAUTILUS_REMOVED,"remove bench");
    h.walk({0,0,-1},130);
    check(h.foot.z<-4&&h.foot.z>-8.4&&h.foot.y>h.cfg.radius+.3,"home stairs");
    h.report("buildings and stairs");
    Game multi(argv[1],42);
    Comparison m(multi);
    const auto guest=multi.join_player(2);
    check(guest!=0,"join");
    m.idle(2);
    const auto guest_pose=multi.player_motion(guest)->pose.p;
    const auto direction=toward(multi.player_motion(m.session)->pose.p,guest_pose);
    m.walk(direction,25);
    const auto stopped=m.foot;
    check(multi.leave_player(guest),"leave");
    m.walk(direction,25);
    check(dist(stopped,m.foot)>.1,"offline collider not removed");
    m.report("online/offline");
    auto saved=home.capture_planet(1);auto player=home.capture_player();
    player.p={.6,-.8,0};player.f={0,0,1};player.motion={};
    Game south(argv[1],42);
    check(south.restore_split(player,saved),"south restore");
    Comparison s(south);
    s.walk({0,0,1},30);
    s.step({},{},0,NAUTILUS_JUMP);
    s.idle(90);
    s.report("southern slope");
}
