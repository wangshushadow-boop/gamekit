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
}
extern "C" {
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
nautilus_error nautilus_motion_scene_step(nautilus_motion_scene* s,nautilus_motion_state* state,double body_radius,double body_height,
    const nautilus_motion_input* in,const double* curve,uint32_t count,nautilus_vec3* foot){
    if(!s||!state||!in||!foot||!valid_pose({state->p,state->f})||!positive(body_radius)||!positive(body_height)||
       !std::isfinite(state->height_m)||!std::isfinite(state->vertical_speed_mps)||!std::isfinite(state->support_offset_m)||
       !finite(in->velocity)||!finite(in->facing)||!finite(in->dodge_direction)||count>256||
       !valid_rows(curve,count,[](double x){return std::isfinite(x);})||
       (in->launch_jump&&!positive(in->jump_speed_mps))||
       (in->dodge_command&&(!positive(in->dodge_duration_s)||!std::isfinite(in->dodge_elapsed_s)||
                            !std::isfinite(in->dodge_distance_m))))return NAUTILUS_INVALID_ARGUMENT;
    try{
        PlanetMotionState p{{state->p,state->f},state->height_m,state->vertical_speed_mps,state->support_offset_m,bool(state->air_jump_ready)};
        if(in->launch_jump&&(!in->air_jump||p.air_jump_ready)){
            p.vertical_speed_mps=in->jump_speed_mps;
            p.air_jump_ready=!in->air_jump;
        }
        const double dt=motion_step_s;
        const auto ground=[&](Vec3 up){return s->collision.height(up);};
        const auto surface=s->collision.surface(p.pose.p);
        const double water=surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER?.5:1.;
        Vec3 direction=in->velocity;
        double distance=std::sqrt(dot(direction,direction))*dt;
        const bool dodge=in->dodge_command&&in->dodge_elapsed_s<in->dodge_duration_s;
        if(dodge){
            direction=in->dodge_direction;
            distance=in->dodge_distance_m*(dodge_progress(in->dodge_command,in->dodge_elapsed_s+dt,in->dodge_duration_s,{curve,count})-
                dodge_progress(in->dodge_command,in->dodge_elapsed_s,in->dodge_duration_s,{curve,count}));
        }else if(dot(in->facing,in->facing)>1e-12)p.pose.f=toward(p.pose.p,in->facing);
        Vec3 delta{};
        if(dot(direction,direction)>1e-12&&distance>0){
            direction=toward(p.pose.p,direction);
            delta=scale(direction,motion_ground_speed({p.pose.p,direction},distance*water/dt,s->radius,s->gravity,ground)*dt);
        }
        std::vector<nautilus_motion_collider> nearby;
        for(const auto& a:s->actors){
            const Vec3 off{a.up.x-p.pose.p.x,a.up.y-p.pose.p.y,a.up.z-p.pose.p.z};
            const double reach=std::sqrt(dot(delta,delta))+body_radius+a.radius+.5;
            if(dot(off,off)*s->radius*s->radius<=reach*reach)nearby.push_back(a);
        }
        s->collision.step(p,body_radius,body_height,delta,dt,true,s->gravity,nearby);
        *state={p.pose.p,p.pose.f,p.height_m,p.vertical_speed_mps,p.support_offset_m,uint32_t(p.air_jump_ready)};
        *foot=scale(p.pose.p,s->radius+ground(p.pose.p)+p.height_m+p.support_offset_m);
        return NAUTILUS_OK;
    }catch(...){return NAUTILUS_INTERNAL_ERROR;}
}
}
