#include "nautilus/systems/movement_system.hpp"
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
                return spatial_.distance(candidate.p,other.pose.p)<radius+body_radius(other.kind)+.04;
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
    if(player_motion_&&actor.session){
        const auto delta=scale(actor.pose.f,distance_m);
        if(!pending_motion_)return move_player(actor,delta,dt,false);
        *pending_motion_=add(*pending_motion_,delta);
        return true;
    }
    const auto from=actor.pose.p;
    std::vector<double> bodies;
    const double radius=body_radius(actor.kind);
    const double reach=std::abs(distance_m)+3*radius+.08+max_body_radius();
    for(auto i:spatial_.actors_near(actor.pose.p,reach,actors_.size())){
        const auto& other=actors_[i];
        if(other.id==actor.id||!other.id)continue;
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
    const auto surface=planet_.surface(p);return surface==NAUTILUS_WATER||surface==NAUTILUS_RIVER;
}
double MovementSystem::ground_speed(Pose direction,double speed_mps)const noexcept{
    if(speed_mps==0)return 0;
    // 沿行进方向取半步前后的高差，避免台阶边缘的瞬时坡度随帧长变化。
    constexpr double stride_m=.4;
    const double half_arc=std::copysign(.5*stride_m/config_.radius,speed_mps);
    Pose behind=direction;
    advance(behind,-half_arc);
    advance(direction,half_arc);
    const double rise=planet_.height(direction.p)-planet_.height(behind.p);
    const double path=std::hypot(stride_m,rise);
    // 坡面重力分量为 -g sin(坡角)。按 0.3 秒的步态响应修正速度，
    // 再乘 cos(坡角) 投影回球面。限幅模拟主动控速，避免陡坡倒滑。
    constexpr double response_s=.3;
    const double speed=std::abs(speed_mps);
    const double along=std::clamp(speed-config_.gravity*rise/path*response_s,.5*speed,1.3*speed);
    return std::copysign(along*(stride_m/path),speed_mps);
}
double MovementSystem::update_actor(ActorRuntime& player,double dt,ActionSystem& actions,bool projectile){
    const auto& c=config_;
    auto& input=*player.control;auto& combat=*player.combat;
    const auto& policies=actions.policies();
    const bool physical=player_motion_&&player.session;
    if(physical)pending_motion_=Vec3{};
    else if(player.vertical_speed_||player.height_){
        const double previous=player.height_;
        spatial_.move_vertical(player,dt);
        // 越过低矮生物后若仍在其上方，下落时先落在身体顶部。
        if(player.height_<previous){
            const double radius=body_radius(player.kind);
            for(auto i:spatial_.actors_near(player.pose.p,radius+max_body_radius(),actors_.size())){
                const auto& other=actors_[i];
                if(!other.id||other.id==player.id)continue;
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
    if(sustained==AbilityKind::guard){player.stance_=NAUTILUS_GUARD;speed=c.crouch_speed;}
    else if(!player.height_&&(input.flags_&NAUTILUS_INPUT_CROUCH)){player.stance_=NAUTILUS_CROUCH;speed=c.crouch_speed;}
    else if((input.flags_&NAUTILUS_INPUT_SPRINT)&&input.walk_>0&&policies.sprint.permits(actions.actor_tags(player))&&
        actions.spend_stamina(player,c.sprint_stamina_per_s*dt)){player.stance_=NAUTILUS_SPRINT;speed=c.sprint_speed;}
    // 持续能力已由动作域准入并计时；运动域只消费姿态和速度。
    // 水域可涉水通行，但速度减半；建筑和种植仍需陆地。
    const bool bow_aim=projectile&&sustained==AbilityKind::aim;
    if(bow_aim)speed=c.crouch_speed;
    if(water_at(player.pose.p))speed*=.5;
    // 主动移动倍率由动作定义提供，自动接敌仍使用未缩放的移动速度。
    const auto* action=combat.attack_definition_;
    const double movement_scale=actions.attack_remaining(player)>0&&combat.melee_step_m_<=0&&!bow_aim?(action?action->movement_scale:0.):1.;
    if(player.status.push_remaining_s>1e-9&&player.status.push_remaining_m>1e-9){
        const auto before=player.pose;
        const double slice=std::min(dt,player.status.push_remaining_s);
        const double displacement=player.status.push_remaining_m*slice/player.status.push_remaining_s;
        execute(player,ActorCommand::move(player.id,toward(player.pose.p,player.status.push_direction)),displacement,slice,false);
        player.status.push_direction=player.pose.f;player.pose.f=transport_tangent(before.p,player.pose.p,before.f);
        player.status.push_remaining_m=std::max(0.,player.status.push_remaining_m-displacement);
        player.status.push_remaining_s=std::max(0.,player.status.push_remaining_s-slice);
    }
    if(player.status.staggered()){
        input.walk_forward_.reset();
    }else if(actions.dodge_elapsed(player)>=0){
        input.walk_forward_.reset();
        const bool step_dodge=player.state.body().timeline.id()==NAUTILUS_STEP_EVADE;
        player.stance_=step_dodge?NAUTILUS_STEP_DODGE:NAUTILUS_DODGE;
        const double previous=player.state.body().timeline.elapsed();
        player.state.body().timeline.advance(dt);
        const double next=player.state.body().timeline.elapsed();
        // 权威位移以米计算；两种闪避均保存原朝向，球面法向变化时平行传输。
        const double distance_m=step_dodge?c.step_dodge_distance_m:c.dodge_distance_m;
        const double delta=distance_m*(actions.dodge_progress(player,next)-actions.dodge_progress(player,previous));
        const auto before_pose=player.pose;
        execute(player,ActorCommand::move(player.id,toward(before_pose.p,input.dodge_direction_)),delta*(water_at(before_pose.p)?.5:1.),dt,false);
        input.dodge_direction_=player.pose.f;
        player.pose.f=transport_tangent(before_pose.p,player.pose.p,before_pose.f);
    }else if(movement_scale<=0){
        // 挥击动画双脚着地，收招后恢复方向输入。
        input.walk_forward_.reset();
    }else if(input.movement_){
        if(input.walk_){
            execute(player,ActorCommand::move(player.id,toward(player.pose.p,*input.movement_)),speed*dt*movement_scale,dt,false,true);
        }
        if(dot(input.facing_,input.facing_)>0)player.pose.f=toward(player.pose.p,input.facing_);
    }else if(input.walk_){
        // 持续行走时保留输入基准，避免每个固定步都在上一次斜向上再转 45 度。
        Pose movement{player.pose.p,input.walk_forward_.value_or(player.pose.f)};
        const double offset=input.walk_*input.steer_*std::numbers::pi/4;
        if(input.steer_)turn(movement,offset);
        const auto requested_facing=movement.f;
        execute(player,ActorCommand::move(player.id,movement.f),input.walk_*speed*dt*movement_scale,dt,false,true);
        movement=player.pose;
        // 身体朝向保持输入意图的切向投影，不因侧滑实际速度而突然旋转。
        player.pose.f=toward(movement.p,requested_facing);
        movement.f=player.pose.f;
        if(input.steer_)turn(movement,-offset);
        input.walk_forward_=movement.f;
    }else{
        input.walk_forward_.reset();
        if(input.steer_)turn(player.pose,input.steer_*c.turn_speed*dt);
    }
    if(physical){
        const auto displacement=*pending_motion_;
        pending_motion_.reset();
        move_player(player,displacement,dt,true);
    }
    return speed;
}
}
