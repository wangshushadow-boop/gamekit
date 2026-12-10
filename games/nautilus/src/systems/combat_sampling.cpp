#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/actor/world_query.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
namespace nautilus {
namespace {
Vec3 lerp(Vec3 a,Vec3 b,double t)noexcept{return add(a,scale(sub(b,a),t));}
Vec3 unit(Vec3 p)noexcept{const double n=std::sqrt(dot(p,p));return n>1e-9?scale(p,1/n):Vec3{};}
}
void CombatExecutor::load_geometry(const std::filesystem::path& root){
    replace_geometry(CombatGeometry::load(root),false);
}
void CombatExecutor::replace_geometry(CombatGeometry candidate,bool validate_only){
    // 候选执行器复用当前装备、动作与骨架校验，失败时保留原有几何与飞行箭。
    validate_weapon_profiles(weapon_system_,ability_system_,candidate);
    if(!validate_only){
        geometry_=std::move(candidate);
        movement_system_.set_bodies(geometry_);
        // 几何热更新只使刃线缓存失效，保留本次攻击已命中的实例，避免重复伤害。
        for(auto& actor:actors_)if(actor.authority_hits)actor.authority_hits->blade_elapsed=-1;
    }
}
void CombatExecutor::validate_pose_sampler(const AbilitySystem& abilities)const{
    validate_weapon_profiles(weapon_system_,abilities);
}
void CombatExecutor::validate_weapon_profiles(const WeaponSystem& weapons,const AbilitySystem& abilities,const CombatGeometry& geometry)const{
    const auto& actor=actors_.player();
    const auto& fists=weapons.profile(unarmed_gear);
    if(!geometry.blade("fist")||!fists.guard||!geometry.shield(fists.guard->geometry))throw std::runtime_error("缺少徒手攻防几何");
    if(pose_sampler_){
        sample_socket(actor,unarmed_gear,1,fists.guard->animation,geometry.shield(fists.guard->geometry)->phase,0);
        for(const auto& action:abilities.definitions())if(action.moveset_index==fists.attack->moveset_index)
            sample_socket(actor,unarmed_gear,0,action.animation,geometry.contact_phase(action.animation),0);
    }
    for(uint32_t gear=1;gear<=inventory_system_.gear_count();++gear){
        const auto& row=inventory_system_.catalog().at(gear-1);
        const auto& profile=weapons.profile(gear);
        // 换装也是配置动画：启动与热更新时用实际装备挂点验证，不能回退到待机。
        if(pose_sampler_&&(profile.attack||profile.guard)){
            const auto socket=profile.attack?profile.attack->socket:profile.guard->socket;
            sample_socket(actor,gear,static_cast<uint32_t>(socket),profile.switch_animation,.5,0);
        }
        if(profile.guard){
            const auto* shape=geometry.shield(profile.guard->geometry);
            if(!shape)throw std::runtime_error("缺少格挡几何："+row.definition_id);
            if(pose_sampler_)sample_socket(actor,gear,static_cast<uint32_t>(profile.guard->socket==CombatSocket::body?CombatSocket::weapon:profile.guard->socket),profile.guard->animation,shape->phase,0);
        }
        if(!profile.attack)continue;
        const auto& attack=*profile.attack;
        if(attack.projectile){
            const auto& p=*attack.projectile;
            if(!geometry.projectile_origin(p.geometry))throw std::runtime_error("缺少投射几何："+row.definition_id);
            if(pose_sampler_){
                sample_socket(actor,gear,static_cast<uint32_t>(attack.socket),p.prepare_animation,1.,0);
                sample_socket(actor,gear,static_cast<uint32_t>(attack.socket),p.aim_animation,0.,0);
            }
        }else if(!geometry.blade(row.blade))throw std::runtime_error("缺少攻击几何："+row.definition_id);
        if(pose_sampler_){
            for(const auto& action:abilities.definitions())if(action.moveset_index==attack.moveset_index)
                sample_socket(actor,gear,static_cast<uint32_t>(attack.socket),action.animation,geometry.contact_phase(action.animation),0);
        }
    }
}
Vec3 CombatExecutor::ground(const ActorRuntime& a)const noexcept{return scale(a.pose.p,config_.radius+planet_.height(a.pose.p)+a.support_offset_m);}
Capsule CombatExecutor::hurt_body(const ActorRuntime& a)const noexcept{return actor_hit_capsule(a.pose.p,actor_foot_radius(a,config_.radius,planet_.height(a.pose.p)),geometry_.body(a.kind));}
SocketFrame CombatExecutor::sample_socket(const ActorRuntime& a,uint32_t gear,uint32_t socket,std::string_view clip,double phase,uint64_t serial)const{
    nautilus_pose_sample_request q{};
    q.actor_id=a.id;q.serial=serial;q.origin=add(ground(a),scale(a.pose.p,a.height_));q.forward=a.pose.f;q.phase=phase;
    if(serial&&a.combat)q.action_direction=a.combat->action_direction_;
    q.kind=a.kind;q.gear=gear;q.socket=socket;
    if(clip.empty()||clip.size()>=sizeof(q.animation)||!pose_sampler_)throw std::runtime_error("invalid pose sample");
    std::copy(clip.begin(),clip.end(),q.animation);
    nautilus_socket_frame raw{};
    if(pose_sampler_(pose_user_,&q,&raw)!=0)throw std::runtime_error("combat pose provider failed");
    SocketFrame f{raw.origin,raw.x,raw.y,raw.z};
    // 限制异常挂点，避免错误骨架或坐标系造成远距离命中。
    const auto offset=sub(f.origin,q.origin);
    if(!valid_socket(f)||dot(offset,offset)>100)throw std::runtime_error("invalid combat socket transform");
    return f;
}
bool CombatExecutor::guard_available(const ActorRuntime& a,Vec3 incoming)const{
    if(!action_system_.guard_active(a))return false;
    const auto& ability=*weapon_system_.profile(action_system_.guard_gear(a)).guard;
    const bool perfect=action_system_.perfect_guard(a);
    const auto stats=characters_.get_snapshot(a.id);
    if(!stats||!stats.value.alive||stats.value.stamina<(perfect?ability.perfect_stamina:ability.stamina))return false;
    const auto tangent=sub(incoming,scale(a.pose.p,dot(incoming,a.pose.p)));
    return dot(tangent,tangent)<1e-12||angular(a.pose.f,unit(tangent))*180/std::numbers::pi<=ability.half_angle_deg;
}
std::optional<std::pair<SocketFrame,ShieldProfile>> CombatExecutor::guard_shape(const ActorRuntime& a,Vec3 incoming)const{
    if(!guard_available(a,incoming))return {};
    const auto gear=action_system_.guard_gear(a);
    const auto& ability=*weapon_system_.profile(gear).guard;
    const auto* profile=geometry_.shield(ability.geometry);
    if(!profile)throw std::runtime_error("缺少格挡几何");
    if(ability.socket==CombatSocket::body){
        // 横架武器的防区固定在胸前，握点调整不会把防区旋到背后。
        Pose right=a.pose;turn(right,std::numbers::pi/2);
        return std::pair{SocketFrame{add(ground(a),scale(a.pose.p,a.height_)),right.f,a.pose.p,scale(a.pose.f,-1)},*profile};
    }
    if(!pose_sampler_){
        if(gear!=unarmed_gear)return {};
        // 无骨架运行端使用双腕中点的参考位置，仍按局部盒判定。
        Pose right=a.pose;turn(right,std::numbers::pi/2);
        const auto wrist=add(add(ground(a),scale(a.pose.p,a.height_+1.23)),scale(a.pose.f,.28));
        return std::pair{SocketFrame{wrist,right.f,a.pose.p,scale(a.pose.f,-1)},*profile};
    }
    // 使用真正提供格挡能力的装备及挂点；防御不写入攻击拖尾序号。
    return std::pair{sample_socket(a,gear,static_cast<uint32_t>(ability.socket),ability.animation,profile->phase,0),*profile};
}
void CombatExecutor::sampled_sweep(ActorRuntime& owner,double previous_s,double elapsed_s){
    auto& combat=*owner.combat;
    const auto* definition=combat.attack_definition_;if(!definition)return;
    const auto source=actors_.index_of(owner.id);if(!source)return;
    const auto source_id=owner.id,serial=owner.state.body().timeline.serial();
    if(!owner.authority_hits||owner.authority_hits->actor!=source_id||owner.authority_hits->serial!=serial){
        owner.authority_hits=std::make_unique<AuthorityHitLedger>();
        owner.authority_hits->actor=source_id;owner.authority_hits->serial=serial;
    }
    auto& ledger=*owner.authority_hits;
    const auto* blade=geometry_.blade(combat.attack_gear_==unarmed_gear?"fist":inventory_system_.catalog().at(combat.attack_gear_-1).blade);
    if(!blade)throw std::runtime_error("missing blade geometry");
    struct Target{size_t index;ActorId id;Capsule body;std::optional<std::pair<SocketFrame,ShieldProfile>> shield;};
    std::vector<Target> targets;
    for(auto i:spatial_system_.actors_near(owner.pose.p,action_system_.attack_range(owner),actors_.size())){
        const auto& a=actors_[i];
        if(i==*source||a.mode==NAUTILUS_REST||!action_system_.can_attack(owner.id,a.id)||
            distance(owner.pose.p,a.pose.p)>action_system_.attack_range(owner)||
            std::find(ledger.hits.begin(),ledger.hits.end(),a.id)!=ledger.hits.end())continue;
        targets.push_back({i,a.id,hurt_body(a),guard_shape(a,sub(owner.pose.p,a.pose.p))});
    }
    ++combat.attack_debug_.sweep_calls;combat.attack_debug_.candidate_samples+=static_cast<uint32_t>(targets.size());
    if(targets.empty()){ledger.blade_elapsed=-1;return;}
    std::optional<Segment> prior;
    if(std::abs(ledger.blade_elapsed-previous_s)<1e-8)
        prior=Segment{ledger.last_blade[0],ledger.last_blade[1]};
    std::array<Segment,9> samples{};
    for(unsigned i=0;i<=geometry_.substeps;++i){
        const auto elapsed=std::lerp(previous_s,elapsed_s,double(i)/geometry_.substeps);
        const auto phase=geometry_.phase(definition->animation,elapsed,combat.attack_windup_,combat.attack_windup_+combat.attack_recovery_);
        const auto frame=sample_socket(owner,combat.attack_gear_,static_cast<uint32_t>(weapon_system_.profile(combat.attack_gear_).attack->socket),definition->animation,phase,combat.attack_debug_.serial);
        samples[i]={socket_point(frame,blade->local.a),socket_point(frame,blade->local.b)};
    }
    // 所有挂点采样成功才提交命中，避免同一固定步部分采样失败后的半提交。
    for(unsigned i=0;i<=geometry_.substeps;++i){
        const auto& current=samples[i];
        for(const auto& target:targets){
            if(actors_[target.index].id!=target.id||std::find(ledger.hits.begin(),ledger.hits.end(),target.id)!=ledger.hits.end())continue;
            std::optional<Vec3> hit,shield;
            const auto check=[&](Segment path){
                auto body=segment_capsule(path,target.body,blade->radius);
                if(target.shield){
                    auto t=segment_box(path,target.shield->first,target.shield->second,blade->radius);
                    if(t){
                        // 同一段中若人体更早接触，不能用较后的盾面接触覆盖身体命中。
                        auto expanded=target.body;expanded.radius+=blade->radius;
                        const auto body_t=ray_capsule(path,expanded);
                        if(!body_t||*t<=*body_t+1e-8)shield=lerp(path.a,path.b,*t);
                    }
                }
                if(!hit&&body)hit=body;
            };
            // 先检测沿时间推进的刃根、刃尖及中间轨迹，再检测当前刃线。
            if(prior)for(double u:{0.,.25,.5,.75,1.}){check({lerp(prior->a,prior->b,u),lerp(current.a,current.b,u)});if(hit||shield)break;}
            if(!hit&&!shield)check(current);
            if(!hit&&!shield)continue;
            const Vec3 point=shield?*shield:*hit;
            ++combat.attack_debug_.geometry_contacts;ledger.hits.push_back(target.id);
            const bool landed=resolve_hit(*source,target.index,&point,nullptr,shield?&*shield:nullptr,true);
            // 完美格挡、死亡等可同步取消挥击，不能继续用旧动作造成后续命中。
            if(owner.id!=source_id||owner.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION||owner.state.body().timeline.serial()!=serial||!owner.authority_hits)return;
            if(landed)ledger.landed=true;
        }
        prior=current;
    }
    ledger.blade_elapsed=elapsed_s;
    ledger.last_blade={samples[geometry_.substeps].a,samples[geometry_.substeps].b};
}
}
