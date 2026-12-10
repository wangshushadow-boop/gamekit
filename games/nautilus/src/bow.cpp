#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/planet_geometry.hpp"
#include "nautilus/actor/world_query.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nautilus {
namespace {
Vec3 along(Vec3 p,Vec3 d,double t){return {p.x+d.x*t,p.y+d.y*t,p.z+d.z*t};}
Vec3 difference(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 normalized(Vec3 v){const double n=std::hypot(v.x,v.y,v.z);return n>1e-9?scale(v,1/n):Vec3{};}
}

CombatExecutor::ArrowContact CombatExecutor::trace_arrow(ActorId source,Vec3 origin,Vec3 direction,double length,bool include_shields) const{
    ArrowContact nearest{length,0,false};
    // 公共射线求交只消费几何，盾牌的实际命中留给权威飞行结算。
    const auto cylinder=[&](Vec3 up,double radius,double height){
        if(const auto hit=ray_cylinder_distance(origin,direction,nearest.distance,
            scale(up,config_.radius+planet_.height(up)),up,radius,height))nearest={*hit,0,true};
    };
    for(size_t i=0;i<actors_.size();++i){
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||!action_system_.can_attack(source,actor.id))continue;
        const Segment path{origin,along(origin,direction,nearest.distance)};
        const auto body=ray_capsule(path,hurt_body(actor));
        const auto shape=include_shields?guard_shape(actor,scale(direction,-1)):std::nullopt;
        const auto shield=shape?segment_box(path,shape->first,shape->second):std::nullopt;
        if(shield&&(!body||*shield<=*body+1e-8))nearest={nearest.distance*(*shield),i+1,true,true};
        else if(body)nearest={nearest.distance*(*body),i+1,true,false};
    }
    for(const auto& s:scenery_){
        cylinder(s.p,s.radius_m,scenery_height(s));
    }
    for(const auto& r:resources_){
        const double radius=spatial_system_.resource_radius(r.kind);
        cylinder(r.p,radius,resource_height(r.kind,radius));
    }
    for(const auto& b:buildings_){
        const double radius=spatial_system_.building_radius(b.kind);
        cylinder(b.p,radius,building_height(radius));
    }
    if(const auto ground_hit=ray_terrain_distance(origin,direction,nearest.distance,config_.radius,
        [this](Vec3 up){return planet_.height(up);}))nearest={*ground_hit,0,true};
    return nearest;
}

void CombatExecutor::loose_arrow(ActorId source_id,double charge){
    const auto index=actors_.index_of(source_id);if(!index)return;
    auto& player=actors_[*index];if(!player.combat)return;
    auto& combat=*player.combat;
    if(combat.attack_resolved_||player.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION)return; // 同一能力实例最多发射一次
    const auto& attack=weapon_system_.profile(combat.attack_gear_).attack;
    if(!attack||!attack->projectile)return;
    const auto& projectile=*attack->projectile;
    const auto action=action_system_.execution(player);
    const auto aim=claim_projectile(player,action,weapon_system_,world_query());
    if(!aim)return;
    Vec3 origin=aim->origin;
    const auto& target=aim->point;
    if(pose_sampler_){
        const auto* launch=geometry_.projectile_origin(projectile.geometry);
        if(!launch)throw std::runtime_error("missing projectile origin");
        const auto frame=sample_socket(player,combat.attack_gear_,static_cast<uint32_t>(attack->socket),projectile.prepare_animation,charge,player.state.body().timeline.serial());
        origin=socket_point(frame,*launch);
    }
    auto direction=player.pose.f;
    if(target&&valid_unit(combat.action_direction_)){
        direction=combat.action_direction_;
        const auto offset=difference(*target,origin);
        if(dot(offset,direction)>0)direction=normalized(offset);
    }
    const auto source=characters_.get_snapshot(player.id).value.effective_attributes;
    arrows_.push_back({{next_arrow_id_++,origin,direction},source_id,projectile.speed_mps*std::lerp(projectile.min_speed_factor,1.,charge),
        action_system_.attack_range(player),combat.attack_damage_scale_*std::lerp(projectile.min_damage_factor,projectile.max_damage_factor,charge),combat.attack_impact_scale_,source.attack,combat.attack_debug_.serial,combat.attack_gear_,0.,projectile.embedded_s});
}

void CombatExecutor::advance_arrows(double dt){
    // 命中可能同步触发重生；迭代期间回收仅标记，结束再删除。
    struct Guard {bool& flag;~Guard(){flag=false;}} guard{advancing_arrows_};
    advancing_arrows_=true;
    for(auto& arrow:arrows_){
        if(!arrow.source)continue;
        if(arrow.embedded_s>0){
            arrow.embedded_s=std::max(0.,arrow.embedded_s-dt);
            continue;
        }
        auto& flight=arrow.flight;
        const double step=std::min(arrow.remaining,arrow.speed*dt);
        const auto source=actors_.index_of(arrow.source);
        if(!source){arrow.remaining=0;continue;}
        const auto contact=trace_arrow(arrow.source,flight.p,flight.direction,step);
        flight.p=along(flight.p,flight.direction,contact.distance);
        arrow.remaining-=step;
        if(contact.hit)arrow.remaining=0;
        if(contact.actor){
            const bool landed=resolve_hit(*source,contact.actor-1,&flight.p,&arrow,contact.shield?&flight.p:nullptr,pose_sampler_||guard_shape(actors_[contact.actor-1],scale(flight.direction,-1)).has_value());
            auto* state=actors_[*source].combat.get();if(!state)continue;
            for(auto* info:{&state->attack_debug_,&state->last_attack_debug_}){
                if(info->serial!=arrow.attack_serial)continue;
                ++info->geometry_contacts;
                if(landed)++info->applied_hits;
            }
        }else if(contact.hit){
            // 未命中动物时让箭在落点短暂停留，玩家可以据此调整下一箭。
            arrow.embedded_s=arrow.embedded_duration_s;
        }
    }
    std::erase_if(arrows_,[](const Arrow& arrow){return arrow.remaining<=0&&arrow.embedded_s<=0;});
}

void CombatExecutor::remove_arrows(ActorId source)noexcept{
    if(!advancing_arrows_){std::erase_if(arrows_,[&](const Arrow& a){return a.source==source;});return;}
    for(auto& arrow:arrows_)if(arrow.source==source){arrow.source=0;arrow.remaining=0;arrow.embedded_s=0;}
}
void CombatExecutor::read_arrows(std::span<nautilus_arrow> out) const{
    for(size_t i=0;i<arrows_.size();++i)out[i]=arrows_[i].flight;
}
}
