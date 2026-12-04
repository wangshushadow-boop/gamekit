#include "nautilus/systems/combat_executor.hpp"
#include <algorithm>
#include <cmath>

namespace nautilus {
namespace {
Vec3 along(Vec3 p,Vec3 d,double t){return {p.x+d.x*t,p.y+d.y*t,p.z+d.z*t};}
Vec3 difference(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Vec3 normalized(Vec3 v){const double n=std::hypot(v.x,v.y,v.z);return n>1e-9?scale(v,1/n):Vec3{};}
}

CombatExecutor::ArrowContact CombatExecutor::trace_arrow(Vec3 origin,Vec3 direction,double length) const{
    ArrowContact nearest{length,0,false};
    // 使用当地地面为底的有限圆柱。射线沿整段求首次相交，高速箭也不会穿过薄目标。
    const auto cylinder=[&](Vec3 up,double radius,double height,size_t actor){
        const Vec3 base=scale(up,config_.radius+planet_.height(up));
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
    for(size_t i=1;i<actors_.size();++i){
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST)continue;
        const bool rabbit=actor.kind==NAUTILUS_RABBIT;
        cylinder(actor.pose.p,rabbit?.28:.48,rabbit?.65:1.65,i);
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

void CombatExecutor::loose_arrow(double charge){
    const auto& player=actors_[0];
    Vec3 origin=scale(player.pose.p,config_.radius+planet_.height(player.pose.p)+player_actor().height_+1.15);
    auto direction=player.pose.f;
    if(combat_state().bow_sight_){
        const auto& ray=*combat_state().bow_sight_;
        const auto offset_to_grip=difference(ray.grip,origin);
        if(dot(offset_to_grip,offset_to_grip)<4)origin=ray.grip;
        const auto offset_to_camera=difference(ray.camera,origin);
        const double range=action_system_.attack_range()+std::sqrt(dot(offset_to_camera,offset_to_camera));
        const auto target=trace_arrow(ray.camera,ray.direction,range);
        const auto offset=difference(along(ray.camera,ray.direction,target.distance),origin);
        // 镜头贴墙时仍向前出箭，由发射点到目标的实际路径决定阻挡。
        direction=dot(offset,ray.direction)>0?normalized(offset):ray.direction;
        combat_state().bow_sight_.reset();
    }
    const auto source=characters_.get_snapshot(player.id).value.effective_attributes;
    arrows_.push_back({{next_arrow_id_++,origin,direction},weapon_system_.projectile_speed(combat_state().attack_gear_,config_)*std::lerp(.55,1.,charge),
        action_system_.attack_range(),combat_state().attack_damage_scale_*std::lerp(.7,1.5,charge),combat_state().attack_impact_scale_,source.attack,combat_state().attack_debug_.serial,combat_state().attack_gear_});
    combat_state().attack_resolved_=true;
}

void CombatExecutor::advance_arrows(double dt){
    for(auto& arrow:arrows_){
        if(arrow.embedded_s>0){
            arrow.embedded_s=std::max(0.,arrow.embedded_s-dt);
            continue;
        }
        auto& flight=arrow.flight;
        const double step=std::min(arrow.remaining,arrow.speed*dt);
        const auto contact=trace_arrow(flight.p,flight.direction,step);
        flight.p=along(flight.p,flight.direction,contact.distance);
        arrow.remaining-=step;
        if(contact.hit)arrow.remaining=0;
        if(contact.actor){
            const bool landed=resolve_hit(0,contact.actor,&flight.p,&arrow);
            for(auto* info:{&combat_state().attack_debug_,&combat_state().last_attack_debug_}){
                if(info->serial!=arrow.attack_serial)continue;
                ++info->geometry_contacts;
                if(landed)++info->applied_hits;
            }
        }else if(contact.hit){
            // 未命中动物时让箭在落点短暂停留，玩家可以据此调整下一箭。
            arrow.embedded_s=.45;
        }
    }
    std::erase_if(arrows_,[](const Arrow& arrow){return arrow.remaining<=0&&arrow.embedded_s<=0;});
}

void CombatExecutor::read_arrows(std::span<nautilus_arrow> out) const{
    for(size_t i=0;i<arrows_.size();++i)out[i]=arrows_[i].flight;
}
}
