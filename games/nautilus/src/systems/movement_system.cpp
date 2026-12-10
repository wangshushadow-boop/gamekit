#include "nautilus/systems/movement_system.hpp"
#include "nautilus/actor/action_motion.hpp"
#include "nautilus/systems/action_system.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
// 玩家、AI、击退与自动接敌统一经过此处；原有 Motion Provider 保持不变。
double MovementSystem::max_body_radius() const noexcept {
    return std::max({config_.player_radius_m,bodies_[NAUTILUS_BEAST].radius,bodies_[NAUTILUS_RABBIT].radius});
}
std::optional<Pose> MovementSystem::guest_spawn()const{
    // 预留主人的出生点。访客沿院门向外取最近的空位，避免胶囊重叠后被推出去。
    const double radius=config_.player_radius_m;
    const double spacing=2*radius+.08;
    for(double offset=spacing;offset<std::numbers::pi*config_.radius;offset+=spacing){
        const double circumference=2*std::numbers::pi*config_.radius*std::sin(offset/config_.radius);
        const int samples=std::max(8,static_cast<int>(circumference/spacing));
        for(int i=0;i<samples;++i){
            const double a=i*2*std::numbers::pi/samples;
            auto candidate=place(offset*std::sin(a),-offset*std::cos(a),config_.radius);
            if(!spatial_.clear_footprint(candidate.p,radius))continue;
            const bool occupied=std::any_of(actors_.begin(),actors_.end(),[&](const auto& other){
                return other.present()&&spatial_.distance(candidate.p,other.pose.p)<radius+body_radius(other.kind)+.04;
            });
            if(occupied)continue;
            candidate.f=transport_tangent(Pose{}.p,candidate.p,Pose{}.f);
            return candidate;
        }
    }
    return std::nullopt;
}
bool MovementSystem::move_player(ActorRuntime& actor,Vec3 delta,double dt,bool integrate_gravity){
    std::vector<Collider> colliders;
    const double radius=body_radius(actor.kind);
    for(auto i:spatial_.actors_near(actor.pose.p,std::sqrt(dot(delta,delta))+radius+max_body_radius()+.5,actors_.size())){
        const auto& other=actors_[i];
        if(!other.id||other.id==actor.id||!other.present())continue;
        auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        const double base=config_.radius+planet_.height(other.pose.p)+other.height_+other.support_offset_m;
        colliders.push_back({scale(other.pose.p,base),other.pose.p,body_radius(other.kind),bodies_[other.kind].height});
    }
    const auto from=actor.pose.p;
    player_motion_(actor,{radius,bodies_[actor.kind].height},delta,dt,integrate_gravity,colliders);
    spatial_.update_actor(actors_,actor);
    return dot(delta,delta)<1e-12||dot(sub(actor.pose.p,from),delta)*config_.radius>dot(delta,delta)*.01;
}
bool MovementSystem::execute(ActorRuntime& actor,const ActorCommand& command,double distance_m,double dt,bool avoid,bool slide,double limit_m){
    if(command.actor_id!=actor.id||!actor.id||command.kind!=actor_move_command||dt<=0)return false;
    if(command.dodge_direction)actor.pose.f=*command.dodge_direction;
    // 动作曲线给出本步平地位移；统一修正后再限制接敌距离、查询碰撞。
    distance_m=std::clamp(ground_speed(actor.pose,distance_m/dt)*dt,-limit_m,limit_m);
    if(uses_jolt(actor))return move_player(actor,scale(actor.pose.f,distance_m),dt,false);
    const auto from=actor.pose.p;
    std::vector<double> bodies;
    const double radius=body_radius(actor.kind);
    const double reach=std::abs(distance_m)+3*radius+.08+max_body_radius();
    for(auto i:spatial_.actors_near(actor.pose.p,reach,actors_.size())){
        const auto& other=actors_[i];
        if(other.id==actor.id||!other.id||!other.present())continue;
        if(actor.height_>=other.height_+bodies_[other.kind].height||
           other.height_>=actor.height_+bodies_[actor.kind].height)continue;
        const auto stats=characters_.get_snapshot(other.id);
        if(!stats||!stats.value.alive)continue;
        // 移动器加上移动方自身半径，同类和异类都按双方半径之和阻挡。
        const auto p=scale(other.pose.p,config_.radius);
        bodies.insert(bodies.end(),{p.x,p.y,p.z,body_radius(other.kind)});
    }
    const bool moved=spatial_.move_pose(actor.pose,distance_m,radius,avoid,slide,actor.height_,bodies);
    if(actor.height_>0){
        // 垂直重力由 move_vertical 积分一次。按碰撞后的实际落点换算离地高度，
        // 避免腾空时随坡面抬升或下沉，受阻和侧滑也使用真实高差。
        actor.height_+=planet_.height(from)-planet_.height(actor.pose.p);
        if(actor.height_<=0){
            actor.height_=actor.vertical_speed_=0;
            if(actor.control)actor.control->air_jump_ready_=false;
        }
    }
    spatial_.update_actor(actors_,actor);return moved;
}
// 运动与姿态更新；实际位移仍由原有 Motion Provider 执行。
bool MovementSystem::water_at(Vec3 p)const{
    return motion_is_water_surface(planet_.surface(p));
}
double MovementSystem::ground_speed(Pose direction,double speed_mps)const noexcept{
    return motion_ground_speed(direction,speed_mps,config_.radius,config_.gravity,[this](Vec3 p){return planet_.height(p);});
}
double MovementSystem::update_actor(ActorRuntime& player,double dt,ActionSystem& actions,bool projectile){
    const auto& c=config_;
    auto& input=*player.control;

    const bool physical=uses_jolt(player);
    if(!physical&&(player.vertical_speed_||player.height_)){
        const double previous=player.height_;
        spatial_.move_vertical(player,dt);
        // 越过低矮生物后若仍在其上方，下落时先落在身体顶部。
        if(player.height_<previous){
            const double radius=body_radius(player.kind);
            for(auto i:spatial_.actors_near(player.pose.p,radius+max_body_radius(),actors_.size())){
                const auto& other=actors_[i];
                if(!other.id||other.id==player.id||!other.present())continue;
                const double top=other.height_+bodies_[other.kind].height;
                if(top>previous||top<=player.height_||
                   spatial_.distance(player.pose.p,other.pose.p)>=radius+body_radius(other.kind))continue;
                const auto stats=characters_.get_snapshot(other.id);
                if(stats&&stats.value.alive){player.height_=top;player.vertical_speed_=0;}
            }
        }
        if(player.height_==0)input.air_jump_ready_=false;
    }
    double speed=value(characters_.get_snapshot(player.id)).effective_attributes.movement_speed_mps;
    // 无目标巡逻采用慢走，接敌恢复角色原有移速。
    if(player.ai_roam_tick&&!player.target_id)speed=std::min(speed,1.8);
    player.stance_=NAUTILUS_WALK;
    const auto sustained=actions.update_sustained(player,dt);
    const auto tags=actions.actor_tags(player);
    uint32_t allowed=sustained==AbilityKind::guard?uint32_t(NAUTILUS_INPUT_PRIMARY):0u;
    if((input.flags_&NAUTILUS_INPUT_CROUCH)&&actions.crouch_gate().decide(tags)==Admission::start)allowed|=NAUTILUS_INPUT_CROUCH;
    if((input.flags_&NAUTILUS_INPUT_SPRINT)&&actions.sprint_gate(player,dt).decide(tags)==Admission::start)allowed|=NAUTILUS_INPUT_SPRINT;
    player.stance_=movement_stance(allowed,input.walk_>0);
    if(player.stance_==NAUTILUS_SPRINT&&!actions.spend_stamina(player,c.sprint_stamina_per_s*dt))player.stance_=NAUTILUS_WALK;
    const bool bow_aim=projectile&&sustained==AbilityKind::aim;
    const auto pace=motion_pace(player.stance_,bow_aim,speed,c.sprint_speed,c.crouch_speed,planet_.surface(player.pose.p));
    // 主动移动倍率由动作定义提供，自动接敌仍使用未缩放的移动速度。
    const double movement_scale=actions.movement_scale(player,bow_aim);
    Vec3 forced_delta{};
    if(player.status.push_remaining_s>1e-9&&player.status.push_remaining_m>1e-9){
        const auto before=player.pose;
        const double slice=std::min(dt,player.status.push_remaining_s);
        const double displacement=player.status.push_remaining_m*slice/player.status.push_remaining_s;
        const auto direction=toward(player.pose.p,player.status.push_direction);
        if(physical){
            // 击退由权威提供，和主动意图合并后交给共享固定步，不能额外推进重力。
            forced_delta=scale(direction,ground_speed({player.pose.p,direction},displacement/slice)*slice);
            player.status.push_direction=direction;
        }else{
            execute(player,ActorCommand::move(player.id,direction),displacement,slice,false);
            player.status.push_direction=player.pose.f;
            player.pose.f=transport_tangent(before.p,player.pose.p,before.f);
        }
        player.status.push_remaining_m=std::max(0.,player.status.push_remaining_m-displacement);
        player.status.push_remaining_s=std::max(0.,player.status.push_remaining_s-slice);
    }
    DodgeMotion dodge;
    const bool staggered=player.status.staggered();
    if(!staggered&&actions.dodge_elapsed(player)>=0){
        auto& timeline=player.state.body().timeline;
        dodge={timeline.id(),timeline.elapsed(),actions.dodge_duration(player),input.dodge_distance_m_,
               input.dodge_direction_,input.dodge_curve_};
        player.stance_=dodge.command==NAUTILUS_STEP_EVADE?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
        // 权威动作时钟仍由 ActionSystem 管理；共享控制器仅消费本步区间。
        timeline.advance(dt);
    }
    const MotionIntent intent{input.movement_,input.facing_,input.walk_,input.steer_,
        pace.speed,movement_scale,c.turn_speed,pace.surface_scale,staggered};
    if(physical){
        const auto before=player.pose.p;
        step_physical_motion(player,input.walk_forward_,intent,dodge,dt,forced_delta,
            [this](Pose direction,double v){return ground_speed(direction,v);},
            [&](Vec3 delta,double seconds){move_player(player,delta,seconds,true);});
        if(dot(forced_delta,forced_delta)>0)
            player.status.push_direction=transport_tangent(before,player.pose.p,player.status.push_direction);
    }else{
        // 轻量动物及不启用 Jolt 的原生构建保留实际需要的参考移动器。
        drive_motion(player.pose,input.walk_forward_,intent,dodge,dt,
            [&](Vec3 direction,double distance,bool slide){
                execute(player,ActorCommand::move(player.id,direction),distance,dt,false,slide);
            });
    }
    if(dodge.command)input.dodge_direction_=dodge.direction;
    return pace.speed*pace.surface_scale;
}
}
