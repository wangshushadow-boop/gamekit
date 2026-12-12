#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/surface/combat_executor.hpp"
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

SurfaceCombatExecutor::ArrowContact SurfaceCombatExecutor::trace_arrow(ActorId source,Vec3 origin,Vec3 direction,double length,bool include_shields) const{
    WorldRayTrace ray(origin,direction,length);
    for(const auto& actor:actors_){
        if(actor.mode==NAUTILUS_REST||!action_system_.can_attack(source,actor.id))continue;
        ray.actor(actor.id,hurt_body(actor),include_shields?guard_shape(actor,scale(direction,-1)):std::nullopt);
    }
    for(const auto& s:scenery_)ray.obstacle(scale(s.p,config_.radius+planet_.height(s.p)),s.p,s.radius_m,scenery_height(s));
    for(const auto& r:resources_){
        const double radius=spatial_system_.resource_radius(r.kind);
        ray.obstacle(scale(r.p,config_.radius+planet_.height(r.p)),r.p,radius,resource_height(r.kind,radius));
    }
    for(const auto& b:buildings_){
        const double radius=spatial_system_.building_radius(b.kind);
        ray.obstacle(scale(b.p,config_.radius+planet_.height(b.p)),b.p,radius,building_height(radius));
    }
    ray.terrain(ray_terrain_distance(origin,direction,ray.contact().distance,config_.radius,[this](Vec3 up){return planet_.height(up);}));
    const auto& contact=ray.contact();
    const auto index=contact.actor?actors_.index_of(contact.actor):std::nullopt;
    return {contact.distance,index?*index+1:0,contact.hit,contact.shield};
}

void SurfaceCombatExecutor::loose_arrow(const ActorRuntime& player,const AbilityTick::Projectile& request){
    if(!player.combat)return;
    const auto source_id=player.id;
    const auto& combat=*player.combat;
    const auto& attack=weapon_system_.profile(combat.attack_gear_).attack;
    if(!attack||!attack->projectile)return;
    const auto& projectile=*attack->projectile;
    const double charge=request.charge;
    Vec3 origin=request.origin;
    const auto& target=request.point;
    if(pose_sampler_){
        const auto* launch=geometry_.projectile_origin(projectile.geometry);
        if(!launch)throw std::runtime_error("missing projectile origin");
        const auto frame=sample_socket(player,combat.attack_gear_,static_cast<uint32_t>(attack->socket),projectile.prepare_animation,charge,player.state.body().timeline.serial());
        origin=socket_point(frame,*launch);
    }
    auto direction=request.direction;
    if(target&&valid_unit(direction)){
        const auto offset=difference(*target,origin);
        if(dot(offset,direction)>0)direction=normalized(offset);
    }
    const auto source=characters_.get_snapshot(player.id).value.effective_attributes;
    SceneEntities::Reservation arrow(entities_,EntityKind::projectile);
    arrows_.push_back({{arrow.id(),origin,direction},source_id,projectile.speed_mps*std::lerp(projectile.min_speed_factor,1.,charge),
        action_system_.attack_range(player),combat.attack_damage_scale_*std::lerp(projectile.min_damage_factor,projectile.max_damage_factor,charge),combat.attack_impact_scale_,source.attack,combat.attack_debug_.serial,combat.attack_gear_,0.,projectile.embedded_s});
    arrow.commit();
}

void SurfaceCombatExecutor::advance_arrows(double dt){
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
    std::erase_if(arrows_,[&](const Arrow& arrow){
        if(arrow.remaining>0||arrow.embedded_s>0)return false;
        entities_.retire(arrow.flight.id,EntityKind::projectile);return true;
    });
}

void SurfaceCombatExecutor::retire_actor(ActorId source)noexcept{
    combat_system_.retire_actor(source);blade_history_.erase(source);
    if(!advancing_arrows_){
        std::erase_if(arrows_,[&](const Arrow& a){
            if(a.source!=source)return false;
            entities_.retire(a.flight.id,EntityKind::projectile);return true;
        });
        return;
    }
    for(auto& arrow:arrows_)if(arrow.source==source){arrow.source=0;arrow.remaining=0;arrow.embedded_s=0;}
}
void SurfaceCombatExecutor::read_arrows(std::span<nautilus_arrow> out) const{
    for(size_t i=0;i<arrows_.size();++i)out[i]=arrows_[i].flight;
}
}
