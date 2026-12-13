#include "nautilus/game_host.hpp"
#include "nautilus/ecs/world/cartesian_scene.hpp"
#include <cmath>
#include <iostream>
#include <cstdlib>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;

static bool same(Vec3 a,Vec3 b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}

static void check_cartesian(const std::filesystem::path& root,SceneKind kind){
    GameHost world(root);
    CHECK(world.create_universe(1,42)&&world.define_scene({2,kind}));
    CHECK(world.create_instance(3,2)&&world.mount_instance(3,{1}));
    CartesianPose predicted{{5,2,3}};
    for(uint64_t id:{10,11}){
        CHECK(world.create_player(id)&&world.create_character(id)&&world.assign_character_owner(id,id));
        CHECK(world.place_character(id,{1,3},predicted));
    }
    const auto self=world.control_character(10,10),other=world.control_character(11,11);
    CHECK(self&&other);
    const auto& scene=world.instance_view(3);
    auto control=[&]{return cartesian_control(scene,self->session);};
    const auto code=static_cast<uint32_t>(kind);
    const Vec3 up{0,1,0},right{1,0,0};
    if(kind!=SceneKind::space){
        CHECK(!world.post_motion(*self,1,input::Move{up,{},0,0,0,1,true}));
        CHECK(nautilus_cartesian_step(code,10,up,{},&predicted.position,&predicted.forward)==NAUTILUS_INVALID_ARGUMENT);
    }
    const Vec3 movement=kind==SceneKind::space?up:Vec3{0,0,1};
    CHECK(world.post_motion(*self,1,input::Move{movement,right,0,0,0,1,true}));
    CHECK(!control().ack&&same(control().movement,{}));
    // 客户端先用待确认输入推进，随后按投影中本会话已生效的持续输入预测。
    auto advance=[&](Vec3 input,Vec3 facing,uint32_t steps=1){
        const auto speed=control().speed_mps;
        for(uint32_t i=0;i<steps;++i)
            CHECK(nautilus_cartesian_step(code,speed,input,facing,&predicted.position,&predicted.forward)==NAUTILUS_OK);
        CHECK(world.update(steps*simulation_step_ms)==steps);
        const auto actual=std::get<CartesianPose>(world.character_location(10)->placement);
        CHECK(same(predicted.position,actual.position)&&same(predicted.forward,actual.forward));
        CHECK(same(control().movement,input)&&same(cartesian_control(scene,other->session).movement,{}));
    };
    advance(movement,right);
    CHECK(control().ack==1&&same(predicted.forward,right));
    for(int i=0;i<5;++i)advance(control().movement,{});
    const auto stopped=predicted.position;
    world.apply_section("motion.movement.sprint_speed","0",false);
    CHECK(control().speed_mps==0);
    advance(control().movement,{});
    CHECK(same(predicted.position,stopped));
    world.apply_section("motion.movement.sprint_speed","8.125",false);
    CHECK(control().speed_mps==8.125);
    advance(control().movement,{},5);
    CHECK(std::abs(dot(sub(predicted.position,stopped),movement)-5*8.125*motion_step_s)<1e-12);
    CHECK(same(predicted.forward,right));
    CHECK(world.dispatch_input(*self,2,input::Cancel{2,true})==NAUTILUS_OK);
    CHECK(control().ack==2&&same(control().movement,{}));
    const auto cancelled=predicted.position;
    advance({},{});
    CHECK(same(predicted.position,cancelled));
}

static void check_cartesian_limits(){
    const double inf=std::numeric_limits<double>::infinity();
    const Vec3 right{1,0,0},edge{1e12,0,0};
    auto p=edge;
    Vec3 f{0,0,-1};
    CHECK(nautilus_cartesian_step(1,10,right,right,&p,&f)==NAUTILUS_OK);
    CHECK(same(p,edge)&&same(f,right));
    for(auto kind:{0u,4u})CHECK(nautilus_cartesian_step(kind,10,right,{},&p,&f)==NAUTILUS_INVALID_ARGUMENT);
    for(double speed:{-1.,inf})CHECK(nautilus_cartesian_step(1,speed,right,{},&p,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_cartesian_step(1,10,{inf,0,0},{},&p,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_cartesian_step(1,10,right,{0,0,2},&p,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_cartesian_step(1,10,right,{},nullptr,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(nautilus_cartesian_step(1,10,right,{},&f,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(same(p,edge)&&same(f,right));
    p.x=inf;
    CHECK(nautilus_cartesian_step(1,10,right,{0,0,1},&p,&f)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(p.x==inf&&same(f,right));
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    check_cartesian_limits();
    for(auto kind:{SceneKind::space,SceneKind::interior,SceneKind::dungeon})check_cartesian(root,kind);
}
