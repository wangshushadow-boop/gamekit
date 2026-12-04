#include "nautilus/systems/combat_executor.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nautilus {
namespace {
Vec3 along(Vec3 p,Vec3 d,double t){return {p.x+d.x*t,p.y+d.y*t,p.z+d.z*t};}
Vec3 difference(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 normalized(Vec3 v){const double n=std::hypot(v.x,v.y,v.z);return n>1e-9?scale(v,1/n):Vec3{};}
}

CombatExecutor::ArrowContact CombatExecutor::trace_arrow(ActorId source,Vec3 origin,Vec3 direction,double length) const{
    ArrowContact nearest{length,0,false};
    // 使用当地地面为底的有限圆柱。射线沿整段求首次相交，高速箭也不会穿过薄目标。
    const auto cylinder=[&](Vec3 up,double radius,double height,size_t actor,double elevation=0.){
        const Vec3 base=scale(up,config_.radius+planet_.height(up)+elevation);
        const auto delta=difference(origin,base);
        const double y=dot(delta,up),dy=dot(direction,up);
        const auto side=along(delta,up,-y),velocity=along(direction,up,-dy);
        const double a=dot(velocity,velocity),b=dot(side,velocity),c=dot(side,side)-radius*radius;
        double enter=0,leave=nearest.distance;
        if(a>1e-12){
            const double disc=b*b-a*c;
            if(disc<0)return;
            const double root=std::sqrt(disc);
            enter=std::max(enter,(-b-root)/a);
            leave=std::min(leave,(-b+root)/a);
        }else if(c>0)return;
        if(std::abs(dy)>1e-9){
            const double lo=-y/dy,hi=(height-y)/dy;
            enter=std::max(enter,std::min(lo,hi));leave=std::min(leave,std::max(lo,hi));
        }else if(y<0||y>height)return;
        if(enter<=leave)nearest={enter,actor,true};
    };
    for(size_t i=0;i<actors_.size();++i){
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||!action_system_.can_attack(source,actor.id))continue;
        const Segment path{origin,along(origin,direction,nearest.distance)};
        const auto body=ray_capsule(path,hurt_body(actor));
        const auto shape=guard_shape(actor,scale(direction,-1));
        const auto shield=shape?segment_box(path,shape->first,shape->second):std::nullopt;
        if(shield&&(!body||*shield<=*body+1e-8))nearest={nearest.distance*(*shield),i+1,true,true};
        else if(body)nearest={nearest.distance*(*body),i+1,true,false};
    }
    for(const auto& s:scenery_){
        const bool tree=s.kind>=NAUTILUS_SCENERY_TREE&&s.kind<=NAUTILUS_SCENERY_DRY_TREE;
        cylinder(s.p,s.radius_m,tree?3.:2*s.radius_m,0);
    }
    for(const auto& r:resources_){
        const double radius=spatial_system_.resource_radius(r.kind);
        cylinder(r.p,radius,r.kind==NAUTILUS_WOOD?3.:2*radius,0);
    }
    for(const auto& b:buildings_){
        const double radius=spatial_system_.building_radius(b.kind);
        cylinder(b.p,radius,2*radius,0);
    }
    const auto below_ground=[&](double t){
        const auto p=along(origin,direction,t);
        return std::sqrt(dot(p,p))<=config_.radius+planet_.height(normalized(p));
    };
    // 只采样射线向星球靠近、或可能仍处于地表附近的区间。
    const double end=std::min(nearest.distance,std::max(0.,-dot(origin,direction))+2*config_.radius);
    for(double t=0;;t=std::min(t+.25,end)){
        if(below_ground(t)){
            double lo=std::max(0.,t-.25),hi=t;
            for(int i=0;i<8;++i){const double mid=(lo+hi)*.5;if(below_ground(mid))hi=mid;else lo=mid;}
            nearest={hi,0,true};break;
        }
        if(t>=end)break;
    }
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
    Vec3 origin=scale(player.pose.p,config_.radius+planet_.height(player.pose.p)+player.height_+projectile.launch_height_m);
    if(pose_sampler_){
        const auto* launch=geometry_.projectile_origin(projectile.geometry);
        if(!launch)throw std::runtime_error("missing projectile origin");
        const auto frame=sample_socket(player,combat.attack_gear_,static_cast<uint32_t>(attack->socket),projectile.prepare_animation,charge,player.state.body().timeline.serial());
        origin=socket_point(frame,*launch);
    }
    auto direction=player.pose.f;
    const bool explicit_sight=combat.bow_sight_.has_value();
    if(explicit_sight){
        const auto& ray=*combat.bow_sight_;
        const auto offset_to_grip=difference(ray.grip,origin);
        if(!pose_sampler_&&dot(offset_to_grip,offset_to_grip)<4)origin=ray.grip;
        const auto offset_to_camera=difference(ray.camera,origin);
        const double range=action_system_.attack_range(player)+std::sqrt(dot(offset_to_camera,offset_to_camera));
        const auto target=trace_arrow(source_id,ray.camera,ray.direction,range);
        const auto offset=difference(along(ray.camera,ray.direction,target.distance),origin);
        // 镜头贴墙时仍向前出箭，由发射点到目标的实际路径决定阻挡。
        direction=dot(offset,ray.direction)>0?normalized(offset):ray.direction;
        combat.bow_sight_.reset();
    }
    if(!explicit_sight&&combat.projectile_target_&&action_system_.can_attack(player.id,combat.projectile_target_)){
        const auto target=actors_.index_of(combat.projectile_target_);
        if(target){
            const auto& actor=actors_[*target];
            const double h=geometry_.body(actor.kind).height*.5;
            const auto aim=scale(actor.pose.p,config_.radius+planet_.height(actor.pose.p)+actor.height_+h);
            const auto toward_target=normalized(difference(aim,origin));
            if(dot(toward_target,toward_target)>0)direction=toward_target;
        }
    }
    const auto source=characters_.get_snapshot(player.id).value.effective_attributes;
    arrows_.push_back({{next_arrow_id_++,origin,direction},source_id,projectile.speed_mps*std::lerp(projectile.min_speed_factor,1.,charge),
        action_system_.attack_range(player),combat.attack_damage_scale_*std::lerp(projectile.min_damage_factor,projectile.max_damage_factor,charge),combat.attack_impact_scale_,source.attack,combat.attack_debug_.serial,combat.attack_gear_,0.,projectile.embedded_s});
    combat.attack_resolved_=true;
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
            const bool landed=resolve_hit(*source,contact.actor-1,&flight.p,&arrow,contact.shield?&flight.p:nullptr,pose_sampler_!=nullptr);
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
