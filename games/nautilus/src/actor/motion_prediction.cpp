#include "nautilus/actor/planet_collision_scene.hpp"
#include "nautilus/actor/action_motion.hpp"
#include <memory>
#include <limits>

using namespace nautilus;
struct nautilus_motion_scene {
    double radius,gravity;
    PlanetCollisionScene collision;
    std::vector<nautilus_motion_collider> actors;
    nautilus_motion_scene(double r,double g,std::span<const nautilus_terrain_sample> samples,uint32_t capacity)
        :radius(r),gravity(g),collision(r,samples,capacity){}
};
namespace {
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool positive(double x){return std::isfinite(x)&&x>0;}
bool obstacle(const nautilus_motion_obstacle& v){return valid_unit(v.p)&&positive(v.radius);}
bool collider(const nautilus_motion_collider& v){return finite(v.base)&&valid_unit(v.up)&&positive(v.radius)&&positive(v.height);}
template<class T,class Check>bool valid_rows(const T* rows,uint32_t n,Check check){
    return n==0||(rows&&std::all_of(rows,rows+n,check));
}
struct State {
    MotionBodyState body;
    JumpMotionState jump;
    DodgeMotion dodge;
    uint64_t serial=0;
    explicit State(const nautilus_motion_state& s)
        :body{{s.p,s.f},s.height_m,s.vertical_speed_mps,s.support_offset_m},
         jump{s.jump_charge_s,bool(s.air_jump_ready),bool(s.air_jump_press)},
         dodge{s.dodge_command,s.dodge_elapsed_s,s.dodge_duration_s,s.dodge_distance_m,s.dodge_direction,{}},
         serial(s.dodge_serial){}
    void write(nautilus_motion_state& s)const noexcept{
        s={body.pose.p,body.pose.f,body.height_,body.vertical_speed_,body.support_offset_m,
           uint32_t(jump.air_jump_ready_),uint32_t(jump.air_jump_press_),jump.jump_charge_s_,
           dodge.command,dodge.elapsed,dodge.duration,dodge.distance,dodge.direction,serial};
    }
};
bool valid_state(const nautilus_motion_state& s){
    return valid_pose({s.p,s.f})&&std::isfinite(s.height_m)&&s.height_m>=0&&std::isfinite(s.vertical_speed_mps)&&
        std::isfinite(s.support_offset_m)&&std::isfinite(s.jump_charge_s)&&s.jump_charge_s>=0&&
        (!s.dodge_command||((s.dodge_command==NAUTILUS_DODGE_FORWARD||s.dodge_command==NAUTILUS_STEP_EVADE)&&
            positive(s.dodge_duration_s)&&positive(s.dodge_distance_m)&&std::isfinite(s.dodge_elapsed_s)&&
            s.dodge_elapsed_s>=0&&valid_unit(s.dodge_direction)));
}

}
extern "C" {
uint32_t nautilus_motion_available(void){return 1;}
double nautilus_motion_step_seconds(void){return motion_step_s;}
nautilus_error nautilus_motion_scene_create(double radius,double gravity,
    const nautilus_terrain_sample* terrain,uint32_t count,
    const nautilus_motion_obstacle* scenery,uint32_t ns,
    const nautilus_motion_obstacle* resources,uint32_t nr,nautilus_motion_scene** out){
    if(!out)return NAUTILUS_INVALID_ARGUMENT;
    *out=nullptr;
    if(!positive(radius)||!positive(gravity)||count!=NAUTILUS_TERRAIN_WIDTH*NAUTILUS_TERRAIN_HEIGHT||
       !valid_rows(terrain,count,[](const auto& s){return std::isfinite(s.height_m);})||
       ns>100000||nr>100000||!valid_rows(scenery,ns,obstacle)||!valid_rows(resources,nr,obstacle))return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto s=std::make_unique<nautilus_motion_scene>(radius,gravity,std::span<const nautilus_terrain_sample>(terrain,count),ns+nr+4096);
        for(uint32_t i=0;i<ns;++i)s->collision.add_scenery(scenery[i]);
        for(uint32_t i=0;i<nr;++i)s->collision.add_resource(resources[i]);
        s->collision.optimize();
        *out=s.release();return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
void nautilus_motion_scene_destroy(nautilus_motion_scene* s){delete s;}
nautilus_error nautilus_motion_scene_gravity(nautilus_motion_scene* s,double gravity){
    if(!s||!positive(gravity))return NAUTILUS_INVALID_ARGUMENT;
    s->gravity=gravity;return NAUTILUS_OK;
}
nautilus_error nautilus_motion_scene_buildings(nautilus_motion_scene* s,const nautilus_motion_obstacle* rows,uint32_t count){
    if(!s||count>128||!valid_rows(rows,count,obstacle))return NAUTILUS_INVALID_ARGUMENT;
    try{s->collision.buildings({rows,count});return NAUTILUS_OK;}catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_actors(nautilus_motion_scene* s,const nautilus_motion_collider* rows,uint32_t count){
    if(!s||count>2048||!valid_rows(rows,count,collider))return NAUTILUS_INVALID_ARGUMENT;
    try{if(count)s->actors.assign(rows,rows+count);else s->actors.clear();return NAUTILUS_OK;}catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
nautilus_error nautilus_motion_scene_action(nautilus_motion_state* state,const nautilus_motion_action* action){
    if(!state||!action||!valid_state(*state))return NAUTILUS_INVALID_ARGUMENT;
    State p(*state);
    if(action->command==NAUTILUS_JUMP||action->command==NAUTILUS_JUMP_PRESS){
        if(!positive(action->jump_hold_max_s)||!positive(action->jump_min_speed)||
           !positive(action->jump_max_speed)||action->jump_min_speed>action->jump_max_speed)return NAUTILUS_INVALID_ARGUMENT;
        p.jump.command(p.body,action->command,bool(action->admitted),action->jump_hold_max_s,
                       action->jump_min_speed,action->jump_max_speed);
    }else if(action->command==NAUTILUS_DODGE_FORWARD||action->command==NAUTILUS_STEP_EVADE){
        if(action->admitted&&!p.dodge.active()){
            if(!positive(action->dodge_duration_s)||!positive(action->dodge_distance_m)||!finite(action->direction))
                return NAUTILUS_INVALID_ARGUMENT;
            p.dodge={action->command,0.,action->dodge_duration_s,action->dodge_distance_m,
                     dodge_direction(p.body.pose,action->direction),{}};
            p.serial=action->serial;
        }
    }else if(action->command==NAUTILUS_MOTION_CANCEL){
        p.dodge={};p.jump.jump_charge_s_=0;p.jump.air_jump_press_=false;
    }else return NAUTILUS_INVALID_ARGUMENT;
    p.write(*state);return NAUTILUS_OK;
}
nautilus_error nautilus_motion_scene_step(nautilus_motion_scene* s,nautilus_motion_state* state,double body_radius,double body_height,
    const nautilus_motion_input* in,const double* curve,uint32_t count,nautilus_vec3* foot){
    if(!s||!state||!in||!foot||!valid_state(*state)||!positive(body_radius)||!positive(body_height)||
       !finite(in->movement)||!finite(in->facing)||!std::isfinite(in->walk_speed)||in->walk_speed<0||
       !positive(in->sprint_speed)||!positive(in->crouch_speed)||!std::isfinite(in->movement_scale)||in->movement_scale<0||
       !positive(in->jump_hold_max_s)||count>NAUTILUS_MOTION_CURVE_MAX||
       !valid_rows(curve,count,[](double x){return std::isfinite(x)&&x>=0&&x<=1;})||
       (state->dodge_command==NAUTILUS_DODGE_FORWARD&&count<2))return NAUTILUS_INVALID_ARGUMENT;
    try{
        State p(*state);
        p.dodge.curve={curve,count};
        if(!p.dodge.active())p.dodge={};
        const double dt=motion_step_s;
        p.jump.tick(in->charge_allowed&&!in->blocked&&!p.body.airborne()&&!p.dodge.active(),dt,in->jump_hold_max_s);
        const auto ground=[&](Vec3 up){return s->collision.height(up);};
        const auto surface=s->collision.surface(p.body.pose.p);
        const double water=surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER?.5:1.;
        const double speed=stance_speed(in->stance,in->aiming,in->walk_speed,in->sprint_speed,in->crouch_speed);
        const auto before=p.body.pose.p;
        Vec3 delta{};
        std::optional<Vec3> walk_forward;
        drive_motion(p.body.pose,walk_forward,{in->movement,in->facing,dot(in->movement,in->movement)>1e-12?1:0,0,
            speed,in->movement_scale,0.,water,bool(in->blocked)},p.dodge,dt,
            [&](Vec3 direction,double distance,bool){
                p.body.pose.f=direction;
                delta=scale(direction,motion_ground_speed({p.body.pose.p,direction},distance/dt,s->radius,s->gravity,ground)*dt);
            });
        s->collision.step(p.body,p.jump.air_jump_ready_,body_radius,body_height,delta,dt,true,s->gravity,s->actors);
        if(p.dodge.active())p.dodge.direction=transport_tangent(before,p.body.pose.p,p.dodge.direction);
        else {p.dodge={};p.serial=0;}
        p.write(*state);
        *foot=scale(p.body.pose.p,s->radius+ground(p.body.pose.p)+p.body.height_+p.body.support_offset_m);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
