#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/ecs/systems/actor_simulation.hpp"
#include "nautilus/surface/combat_executor.hpp"
#include "nautilus/rules/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
namespace nautilus {
namespace {
template<class T> auto value(T result){if(!result)throw std::runtime_error("Game Kit operation failed");return std::move(result.value);}
}
// 战斗时序、命中校验、反馈和攻击结束；数值仍由通用 Combat 模块计算。
bool SurfaceCombatExecutor::resolve_hit(size_t from,size_t to,const Vec3* contact,const Arrow* arrow,const Vec3* shield_contact,bool shield_tested){
    // 阵营与实例存活决定命中权限，不再依赖玩家数组下标。
    if(from==to||from>=actors_.size()||to>=actors_.size())return false;
    auto& a=actors_[from];auto& b=actors_[to];
    const auto source=value(characters_.get_snapshot(a.id)),target=value(characters_.get_snapshot(b.id));
    auto* attack=a.combat.get();
    if(!a.present()||!b.present())return false;
    const bool player_target=b.character||b.player_controlled();
    if(!source.alive||!target.alive||!hostile(source.faction,target.faction)){if(attack)++attack->attack_debug_.other_rejected;return false;}
    const auto dist=distance(a.pose.p,b.pose.p);
    // 闪避无敌仅在配置的起始窗口内生效，AI 仍继续冲撞。
    const bool innate_active=!arrow&&action_system_.execution(a).kind==AbilityKind::contact_charge;
    if(!combat_system_.permits_contact(b,action_system_)||(innate_active&&surface_height(b)>config_.charge_height))return false;
    const auto gear=arrow?arrow->gear:innate_active?0u:attack?attack->attack_gear_:0u;
    const auto* innate=innate_active?innate_ability(a):nullptr;
    if(!gear&&!innate)return false;
    if(shield_tested&&shield_contact&&!guard_available(b,arrow?scale(arrow->flight.direction,-1):sub(a.pose.p,b.pose.p)))return false;
    if(!arrow&&((gear&&a.action.state.body().id()!=NAUTILUS_PRIMARY_ACTION)||(!gear&&a.action.state.body().id()!=innate_contact_action)))return false;
    const auto impact_scale=innate?innate->impact_scale:(arrow?arrow->impact_scale:attack->attack_impact_scale_);
    HitFacts hit;
    if(action_system_.has_projectile(gear)!=(arrow!=nullptr))return false;
    hit.kind=arrow?AbilityKind::projectile:innate?AbilityKind::contact_charge:AbilityKind::melee;
    if(arrow)hit.projectile_id=arrow->flight.id;
    else hit.action_serial=a.action.state.body().serial();
    hit.external_contact=contact!=nullptr;
    if(gear){
        if(!arrow)hit.range_override=static_cast<float>(action_system_.attack_range(a));
        hit.damage_scale=static_cast<float>(arrow?arrow->damage_scale:attack->attack_damage_scale_);
    }
    if(innate)hit.damage_scale=static_cast<float>(innate->damage_scale);
    if(!arrow&&dist>hit.range_override.value_or(combat_system_.range(false))){if(attack)++attack->attack_debug_.range_rejected;return false;}
    if(!arrow&&!visible(a.pose.p,b.pose.p)){if(attack)++attack->attack_debug_.occluded_rejected;return false;}
    // 盾牌必须实际装备且体力足够；方向扇形先粗筛，Godot 再检测冲撞路径与盾面。
    const bool perfect_timing=action_system_.perfect_guard(b);
    const auto& guard_profile=weapon_system_.profile(action_system_.guard_gear(b)).guard;
    const auto incoming=arrow?scale(arrow->flight.direction,-1):sub(a.pose.p,b.pose.p);
    bool blocking=guard_available(b,incoming);
    Vec3 guard_contact{};bool guard_geometry=false;
    if(blocking&&shield_tested){
        guard_geometry=shield_contact!=nullptr;blocking=guard_geometry;
        if(shield_contact)guard_contact=*shield_contact;
    }else if(blocking&&(pose_sampler_||guard_profile->socket==CombatSocket::body||action_system_.guard_gear(b)==unarmed_gear)){
        // 自身冲撞使用实际运动路径代理；武器/箭矢已经在各自扫掠中检测盾面。
        const auto shape=guard_shape(b,incoming);
        const Segment path{add(ground(a),scale(a.pose.p,surface_height(a)+geometry_.charge_height)),
            add(ground(b),scale(b.pose.p,surface_height(b)+geometry_.guard_height))};
        const auto t=shape?segment_box(path,shape->first,shape->second,geometry_.charge_radius):std::nullopt;
        guard_geometry=t.has_value();blocking=guard_geometry;
        if(t)guard_contact=add(path.a,scale(sub(path.b,path.a),*t));
    }
    const bool perfect=blocking&&perfect_timing;
    // 地表适配器计算接触事实；通用结算负责命中、数值、生命提交。
    hit.angle_deg=static_cast<float>(dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi);
    hit.distance_m=static_cast<float>(std::hypot(dist,std::abs(surface_height(a)-surface_height(b))));
    hit.attack=arrow?arrow->attack:source.effective_attributes.at("attack")+weapon_system_.base_attack(gear);
    hit.blocked=blocking;hit.perfect=perfect;
    hit.guard_factor=static_cast<float>(guard_profile?guard_profile->damage_factor:1.);
    const auto direction=arrow?toward(b.pose.p,arrow->flight.direction):dist>.001?scale(toward(b.pose.p,a.pose.p),-1):toward(b.pose.p,a.pose.f);
    const HitReactionFacts reaction{direction,impact_scale,
        attack&&!arrow&&attack->attack_heavy_,attack&&!arrow&&attack->attack_counter_};
    const auto settled=combat_system_.settle(characters_,action_system_,config_,a,b,hit,reaction);
    if(!settled){if(attack)++attack->attack_debug_.other_rejected;return false;}
    const auto& result=settled->attack;const auto& change=settled->health;
    const float damage=settled->damage;
    const Vec3* impact_point=result.blocked&&guard_geometry?&guard_contact:contact;
    const uint32_t impact_flags=settled->impact_flags|(impact_point?NAUTILUS_IMPACT_CONTACT:0u);
    // 在死亡重生或位移之前捕获命中地点和实例 ID；表现端只消费一次，不参与伤害计算。
    combat_system_.record_impact({0,universe_tick_,a.id,b.id,b.pose.p,direction,impact_point?*impact_point:Vec3{},damage,
        impact_flags,a.profile.appearance,b.profile.appearance,gear});
    if(change.died){
        // 死亡事件优先于所有动作组；已提交的命中事件仍保留。
        if(player_target){
            const auto dead_id=b.id;
            // 本步立即退出查询资格，实体行和空间索引在场景提交时一起更新。
            b.set_mode(NAUTILUS_REST);
            effects_.respawn(effects_.user,dead_id);
            for(auto& animal:actors_){
                if((animal.ai.target_id==dead_id||animal.action.innate_target==dead_id)&&innate_ability(animal)&&animal.behavior.mode!=NAUTILUS_REST&&animal.behavior.mode!=NAUTILUS_IDLE){
                    animal.ai.record_disengage("目标死亡");
                    animal.set_mode(NAUTILUS_RETURN,0);
                }
            }
            effects_.say(effects_.user,NAUTILUS_RESPAWN);
        }
        else{
            // 死亡位置保留到重生，不再瞬移回巢；死亡不继续执行硬直位移。
            b.ai.record_disengage("自身死亡");
            b.set_mode(NAUTILUS_REST,config_.rest);effects_.say(effects_.user,NAUTILUS_ANIMAL_REST);
        }
    }else if(player_target)effects_.say(effects_.user,result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.profile.behavior.algorithm==AIBehavior::forage){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.set_mode(NAUTILUS_FLEE,1.2);effects_.say(effects_.user,NAUTILUS_RABBIT_FLEE);
    }else if(b.profile.combatant()&&innate_ability(b)&&!action_system_.preferred_attack_gear(b)&&
             (!a.player_controlled()||dist<=b.profile.behavior.charge_start_m)&&(!arrow||(in_enemy_view(b.pose,a.pose.p)&&visible(b.pose.p,a.pose.p)))&&
             ((impact_flags&NAUTILUS_IMPACT_STAGGER)||b.behavior.mode==NAUTILUS_IDLE)){
        // 硬直冷却内的轻击不会重新开始已在执行的反击前摇或冲撞。
        effects_.prepare_npc(effects_.user,b.id,a.id);
    }
    if(a.player_controlled()&&!player_target&&b.profile.combatant()){
        // 只从实际命中点通知一次。即使一击致死，附近同伴仍会追击。
        Pose clue;
        const bool estimated=arrow&&(!in_enemy_view(b.pose,a.pose.p)||!visible(b.pose.p,a.pose.p));
        if(estimated){
            // 射手已经隐蔽，只能沿来箭方向估计线索点。
            clue={b.pose.p,scale(direction,-1)};
            advance(clue,config_.enemy_search_radius_m/config_.radius);
        }else clue=a.pose;
        const auto alert=[&](ActorRuntime& npc){
            if(npc.ai.target_id!=a.id)npc.ai.record_disengage("转向新的攻击者");
            if(innate_ability(npc)&&(npc.ai.target_id!=a.id||npc.behavior.mode==NAUTILUS_IDLE||npc.behavior.mode==NAUTILUS_RETURN))
                npc.set_mode(NAUTILUS_CHASE);
            npc.ai.target_id=a.id;
            const auto started=npc.ai.pursuit.sight.target()==a.id?npc.ai.pursuit.started:std::nullopt;
            npc.ai.pursuit={};
            npc.ai.pursuit.started=started;
            // 初始警报使用刻度 0，后续真实目击才允许向同伴更新线索。
            npc.ai.pursuit.sight.observe(a.id,clue,0);
            npc.ai.pursuit.retaliating=true;
            // 受击和同伴警报可以来自背后。先转向线索，再按视野确认目标。
            // 已开始的冲撞保持原方向。
            if(npc.action.state.body().id()!=innate_contact_action&&npc.action.state.body().id()!=innate_windup_action){
                if(distance(npc.pose.p,clue.p)>.001)npc.pose.f=toward(npc.pose.p,clue.p);
                else if(estimated)npc.pose.f=clue.f;
            }
        };
        if(!change.died)alert(b);
        const double range=config_.enemy_assist_range_m;
        if(range>0)for(auto i:spatial_system_.actors_near(b.pose.p,range,actors_.size())){
            auto& npc=actors_[i];
            if(npc.id==b.id||!npc.ai_controlled()||!npc.profile.combatant()||npc.behavior.mode==NAUTILUS_REST||
               distance(b.pose.p,npc.pose.p)>range)continue;
            const auto ally=characters_.get_snapshot(npc.id);
            if(ally&&ally.value.alive&&friendly(ally.value.faction,target.faction))alert(npc);
        }
    }
    return true;
}
bool SurfaceCombatExecutor::commit_contact(ActorRuntime& source,ActorId target){
    const auto a=actors_.index_of(source.id),b=actors_.index_of(target);
    const auto* ability=innate_ability(source);
    return a&&b&&ability&&source.action.state.body().id()==innate_contact_action&&
        distance(source.pose.p,actors_[*b].pose.p)<ability->contact_range_m&&resolve_hit(*a,*b);
}
std::optional<MotionTarget> SurfaceCombatExecutor::motion_target(const ActorRuntime& source,ActorId id)const{
    const auto* target=actors_.find(id);
    if(!target)return {};
    const auto& a=*target;
    return MotionTarget{a.id,a.pose.p,surface_actor_frame(a,config_.radius,planet_.height(a.pose.p)),
        a.behavior.mode!=NAUTILUS_REST&&action_system_.can_attack(source.id,id),visible(source.pose.p,a.pose.p),a.profile.appearance};
}
void SurfaceCombatExecutor::execute_active(ActorRuntime& owner,const AbilityTick& tick){
    if(!tick.active_window||!owner.combat||owner.action.state.body().id()!=NAUTILUS_PRIMARY_ACTION||
       owner.action.state.body().serial()!=tick.serial)return;
    const auto source=actors_.index_of(owner.id);if(!source)return;
    const auto& combat=*owner.combat;
    auto& ledger=combat_system_.action_commit(owner.id,tick.serial);
    switch(tick.execution.kind){
        case AbilityKind::projectile:
            if(tick.projectile&&!ledger.once_committed){ledger.once_committed=true;loose_arrow(owner,*tick.projectile);}
            break;
        case AbilityKind::gather:
            if(tick.first_active&&!ledger.once_committed){
                ledger.once_committed=true;
                if(combat.gather_target_)effects_.collect(effects_.user,owner,*combat.gather_target_);
                else if(owner.player_controlled())effects_.say(effects_.user,NAUTILUS_RESOURCE_MISSING);
            }
            break;
        case AbilityKind::melee:
            if(pose_sampler_){
                const auto id=owner.id;
                const double end=combat.attack_windup_+combat.attack_active_;
                sampled_sweep(owner,std::clamp(tick.previous,combat.attack_windup_,end),std::clamp(tick.elapsed,combat.attack_windup_,end));
                if(owner.id!=id||owner.action.state.body().id()!=NAUTILUS_PRIMARY_ACTION||
                   owner.action.state.body().serial()!=tick.serial)return;
                auto& hit=combat_system_.action_commit(owner.id,tick.serial);
                if(tick.last_active&&!hit.finish_notified){hit.finish_notified=true;if(!hit.landed)effects_.say(effects_.user,NAUTILUS_MISS);}
            }else if(tick.first_active&&!ledger.once_committed){
                ledger.once_committed=true;
                const auto target=action_system_.melee_target_index(owner);
                if(target&&actors_[*target].behavior.mode!=NAUTILUS_REST&&resolve_hit(*source,*target))return;
                if(owner.player_controlled())effects_.say(effects_.user,NAUTILUS_MISS);
            }
            break;
        default:break;
    }
}
ActorWorldQuery SurfaceCombatExecutor::world_query() const noexcept {
    return {this,&geometry_,
        [](const void* u,const ActorRuntime& a){
            const auto& g=*static_cast<const SurfaceCombatExecutor*>(u);
            return surface_actor_frame(a,g.config_.radius,g.planet_.height(a.pose.p));
        },
        [](const void* u,const ActorRuntime& a,ActorId id){return static_cast<const SurfaceCombatExecutor*>(u)->motion_target(a,id);},
        [](const void* u,Vec3 up,double range){
            const auto& g=*static_cast<const SurfaceCombatExecutor*>(u);
            return g.spatial_system_.cells().ids_within(up,range,layer(Layer::actor));
        },
        [](const void* u,EntityId id)->std::optional<MotionResource>{
            const auto& g=*static_cast<const SurfaceCombatExecutor*>(u);
            const auto slot=g.spatial_system_.cells().payload(id,Layer::resource);
            if(!slot)return {};
            const auto& n=g.resources_.at(*slot);
            return MotionResource{n.p,surface_frame(n.p,g.config_.radius+g.planet_.height(n.p)),g.spatial_system_.resource_radius(n.kind),n.kind,n.ready==0};
        },
        [](const void* u,Vec3 up,double range){
            const auto& g=*static_cast<const SurfaceCombatExecutor*>(u);
            return g.spatial_system_.cells().ids_within(up,range,layer(Layer::resource));
        },
        [](const void* u,const ActorRuntime& a,Vec3 origin,Vec3 direction,double length){
            return static_cast<const SurfaceCombatExecutor*>(u)->trace_arrow(a.id,origin,direction,length,false).distance;
        },
        false,
        [](const void* u,const ActorRuntime& a,bool directional){
            const auto& g=*static_cast<const SurfaceCombatExecutor*>(u);
            return !directional||surface_height(a)<=g.config_.charge_height;
        }
    };
}
ActorEffectPort SurfaceCombatExecutor::effect_port() noexcept {
    return {this,
        [](void* u,ActorRuntime& a,const AbilityTick& tick){static_cast<SurfaceCombatExecutor*>(u)->execute_active(a,tick);},
        [](void* u,ActorRuntime& a,ActorId target){return static_cast<SurfaceCombatExecutor*>(u)->commit_contact(a,target);}};
}
}
