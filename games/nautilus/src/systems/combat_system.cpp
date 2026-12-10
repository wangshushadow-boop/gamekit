#include "nautilus/actor/actor_simulation.hpp"
#include "nautilus/systems/combat_executor.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include "gamekit/combat/template_loader.hpp"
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
namespace co=gamekit::combat;
void CombatSystem::load_rules(const std::filesystem::path& root){
    rule_=value(co::load_template(root/"combat.yaml")).rule;
    projectile_rule_=value(co::load_template(root/"templates/combat/projectile.yaml")).rule;
}
float CombatSystem::roll(){return std::min(std::generate_canonical<float,24>(rng_),std::nextafter(1.f,0.f));}
// 有界事件队列不进入存档；事件序号由战斗系统统一分配。
void CombatSystem::record_impact(nautilus_impact impact){
    if(impacts_.size()>=256)impacts_.pop_front();
    impact.event_id=next_impact_id_++;
    impacts_.push_back(impact);
}
uint32_t CombatSystem::read_impacts(std::span<nautilus_impact> out){
    uint32_t written=0;
    while(written<out.size()&&!impacts_.empty()){out[written++]=impacts_.front();impacts_.pop_front();}
    return written;
}
// 战斗时序、命中校验、反馈和攻击结束；数值仍由通用 Combat 模块计算。
bool CombatExecutor::resolve_hit(size_t from,size_t to,const Vec3* contact,const Arrow* arrow,const Vec3* shield_contact,bool shield_tested){
    // 阵营与实例存活决定命中权限，不再依赖玩家数组下标。
    if(from==to||from>=actors_.size()||to>=actors_.size())return false;
    auto& a=actors_[from];auto& b=actors_[to];
    const auto source=value(characters_.get_snapshot(a.id)),target=value(characters_.get_snapshot(b.id));
    auto* attack=a.combat.get();auto* defense=b.combat.get();
    if(!a.present()||!b.present())return false;
    const bool player_target=b.player_id!=0;
    if(!source.alive||!target.alive||!hostile(source.faction,target.faction)){if(attack)++attack->attack_debug_.other_rejected;return false;}
    const auto dist=distance(a.pose.p,b.pose.p);
    // 闪避无敌仅在配置的起始窗口内生效，AI 仍继续冲撞。
    const auto target_tags=action_system_.actor_tags(b);
    if((target_tags&nautilus::action_tags::invulnerable)||(!attack&&b.height_>config_.charge_height))return false;
    const auto gear=arrow?arrow->gear:attack?attack->attack_gear_:0u;
    const auto* innate=!gear?innate_ability(a.kind):nullptr;
    if(!gear&&!innate)return false;
    if(shield_tested&&shield_contact&&!guard_available(b,arrow?scale(arrow->flight.direction,-1):sub(a.pose.p,b.pose.p)))return false;
    if(!arrow&&((gear&&a.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION)||(!gear&&a.mode!=NAUTILUS_CHARGE)))return false;
    const auto impact_scale=innate?innate->impact_scale:(arrow?arrow->impact_scale:attack->attack_impact_scale_);
    auto attack_rule=action_system_.has_projectile(gear)?combat_system_.projectile_rule():combat_system_.normal_rule();
    if(gear){
        if(!arrow)attack_rule.range_m=static_cast<float>(action_system_.attack_range(a));
        attack_rule.damage_multiplier*=static_cast<float>(arrow?arrow->damage_scale:attack->attack_damage_scale_);
    }
    if(innate)attack_rule.damage_multiplier*=static_cast<float>(innate->damage_scale);
    if(!arrow&&dist>attack_rule.range_m){if(attack)++attack->attack_debug_.range_rejected;return false;}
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
        const Segment path{add(ground(a),scale(a.pose.p,a.height_+geometry_.charge_height)),
            add(ground(b),scale(b.pose.p,b.height_+geometry_.guard_height))};
        const auto t=shape?segment_box(path,shape->first,shape->second,geometry_.charge_radius):std::nullopt;
        guard_geometry=t.has_value();blocking=guard_geometry;
        if(t)guard_contact=add(path.a,scale(sub(path.b,path.a),*t));
    }
    const bool perfect=blocking&&perfect_timing;
    const auto angle=dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi;
    const auto height=std::abs(a.height_-b.height_);
    co::AttackInput input{{contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,contact?1u:0u,static_cast<float>(std::hypot(dist,height)),static_cast<float>(angle),combat_system_.roll()},
        {arrow?arrow->attack:source.effective_attributes.attack+weapon_system_.base_attack(gear),combat_system_.roll()},
        {target.effective_attributes.defense,0,blocking?1.f:0.f,static_cast<float>(perfect?0.:guard_profile?guard_profile->damage_factor:1.),0}};
    co::AttackResult result{};
    require(co::resolve_attack(attack_rule,input,result)==COMBAT_OK,"combat resolve");
    if(!result.hit){if(attack)++attack->attack_debug_.other_rejected;return false;}
    if(attack&&!arrow)++attack->attack_debug_.applied_hits;
    co::EffectResult effect{};
    require(co::calculate_effect({target.health,target.effective_attributes.max_health,-result.final_damage},effect)==COMBAT_OK,"combat effect");
    const auto change=value(characters_.apply_health_delta(b.id,effect.applied_delta));
    const float damage=std::max(0.f,target.health-change.health);
    const auto direction=arrow?toward(b.pose.p,arrow->flight.direction):dist>.001?scale(toward(b.pose.p,a.pose.p),-1):toward(b.pose.p,a.pose.f);
    const Vec3* impact_point=result.blocked&&guard_geometry?&guard_contact:contact;
    uint32_t impact_flags=(result.blocked?NAUTILUS_IMPACT_BLOCKED:0u)|
        (result.critical?NAUTILUS_IMPACT_CRITICAL:0u)|(change.died?NAUTILUS_IMPACT_KILLED:0u)|
        (attack&&!arrow&&attack->attack_heavy_?NAUTILUS_IMPACT_HEAVY:0u)|(attack&&!arrow&&attack->attack_counter_?NAUTILUS_IMPACT_COUNTER:0u)|
        (impact_point?NAUTILUS_IMPACT_CONTACT:0u)|(result.blocked&&perfect?NAUTILUS_IMPACT_PERFECT_GUARD:0u);
    if(defense&&result.blocked&&!change.died){
        action_system_.consume_guard(b,perfect,impact_scale);
        if(perfect){
            // 能力中断由动作域负责；已提交的命中不可回滚。
            if(innate)action_system_.interrupt_innate(a,config_.perfect_guard_stun_s);
            else if(!arrow){action_system_.cancel_attack(a);a.status.hit_stun=config_.perfect_guard_stun_s;}
        }
    }
    // 所有角色依据身体类型的韧性及动作标签承受硬直/击退；控制者不参与计算。
    if(damage>0&&!result.blocked&&!change.died)
        b.status.poise_damage+=impact_scale;
    const double poise=(b.kind==NAUTILUS_PLAYER?config_.human_poise:b.kind==NAUTILUS_RABBIT?config_.rabbit_poise:config_.beast_poise)*
        ((target_tags&nautilus::action_tags::poise_boosted)?config_.charge_poise_scale:1.);
    if(damage>0&&!result.blocked&&!change.died&&!(target_tags&nautilus::action_tags::super_armor)&&b.status.hit_stun_cooldown<=0&&b.status.poise_damage+1e-9>=poise){
        b.status.poise_damage=0;
        b.status.hit_stun=config_.hit_stun_s*impact_scale;
        b.status.hit_stun_cooldown=std::max(config_.hit_stun_cooldown_s,b.status.hit_stun);
        b.status.push_remaining_m=config_.knockback_m*impact_scale;
        b.status.push_remaining_s=config_.knockback_s*impact_scale;b.status.push_direction=direction;
        impact_flags|=NAUTILUS_IMPACT_STAGGER;
        // 同种武器角色同样中断；野兽等自身能力保留原受击暂停策略。
        if(b.control)action_system_.clear_actor_actions(b);
    }
    // 在死亡重生或位移之前捕获命中地点和实例 ID；表现端只消费一次，不参与伤害计算。
    combat_system_.record_impact({0,universe_tick_,a.id,b.id,b.pose.p,direction,impact_point?*impact_point:Vec3{},damage,
        impact_flags,a.kind,b.kind,gear});
    if(change.died){
        // 死亡事件优先于所有动作组；已提交的命中事件仍保留。
        action_system_.clear_actor_actions(b);b.status.clear();
        if(player_target){
            const auto dead_id=b.id;
            effects_.respawn(effects_.user,to);
            for(auto& animal:actors_){
                if(animal.target_id==dead_id&&innate_ability(animal.kind)&&animal.mode!=NAUTILUS_REST&&animal.mode!=NAUTILUS_IDLE){
                    animal.record_disengage("目标死亡");
                    animal.set_mode(NAUTILUS_RETURN,0);
                }
            }
            effects_.say(effects_.user,NAUTILUS_RESPAWN);
        }
        else{
            // 死亡位置保留到重生，不再瞬移回巢；死亡不继续执行硬直位移。
            b.status.hit_stun=b.status.push_remaining_m=b.status.push_remaining_s=0;
            b.record_disengage("自身死亡");
            b.set_mode(NAUTILUS_REST,config_.rest);effects_.say(effects_.user,NAUTILUS_ANIMAL_REST);
        }
    }else if(player_target)effects_.say(effects_.user,result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.kind==NAUTILUS_RABBIT){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.set_mode(NAUTILUS_FLEE,1.2);effects_.say(effects_.user,NAUTILUS_RABBIT_FLEE);
    }else if(innate_ability(b.kind)&&!action_system_.preferred_attack_gear(b)&&
             (!a.player_id||dist<=config_.beast_charge_start_m)&&(!arrow||(in_enemy_view(b.pose,a.pose.p)&&visible(b.pose.p,a.pose.p)))&&
             ((impact_flags&NAUTILUS_IMPACT_STAGGER)||b.mode==NAUTILUS_IDLE)){
        // 硬直冷却内的轻击不会重新开始已在执行的反击前摇或冲撞。
        effects_.prepare_npc(effects_.user,b.id,a.id);
    }
    if(a.player_id&&!player_target&&b.kind!=NAUTILUS_RABBIT){
        // 只从实际命中点通知一次。即使一击致死，附近同伴仍会追击。
        Pose clue=a.pose;
        const bool estimated=arrow&&(!in_enemy_view(b.pose,a.pose.p)||!visible(b.pose.p,a.pose.p));
        if(estimated){
            // 射手已经隐蔽，只能沿来箭方向估计线索点。
            clue={b.pose.p,scale(direction,-1)};
            advance(clue,config_.enemy_search_radius_m/config_.radius);
        }
        const auto alert=[&](ActorRuntime& npc){
            if(npc.target_id!=a.id)npc.record_disengage("转向新的攻击者");
            if(!npc.control&&(npc.target_id!=a.id||npc.mode==NAUTILUS_IDLE||npc.mode==NAUTILUS_RETURN))
                npc.set_mode(NAUTILUS_CHASE);
            npc.target_id=a.id;
            const auto started=npc.pursuit.target==a.id?npc.pursuit.started:std::nullopt;
            npc.pursuit={};
            npc.pursuit.started=started;
            npc.pursuit.target=a.id;npc.pursuit.clue=clue;
            npc.pursuit.retaliating=true;
            // 受击和同伴警报可以来自背后。先转向线索，再按视野确认目标。
            // 已开始的冲撞保持原方向。
            if(npc.mode!=NAUTILUS_CHARGE&&npc.mode!=NAUTILUS_WINDUP){
                if(distance(npc.pose.p,clue.p)>.001)npc.pose.f=toward(npc.pose.p,clue.p);
                else if(estimated)npc.pose.f=clue.f;
            }
        };
        if(!change.died)alert(b);
        const double range=config_.enemy_assist_range_m;
        if(range>0)for(auto i:spatial_system_.actors_near(b.pose.p,range,actors_.size())){
            auto& npc=actors_[i];
            if(npc.id==b.id||npc.player_id||npc.kind==NAUTILUS_RABBIT||npc.mode==NAUTILUS_REST||
               distance(b.pose.p,npc.pose.p)>range)continue;
            const auto ally=characters_.get_snapshot(npc.id);
            if(ally&&ally.value.alive&&ally.value.faction==target.faction)alert(npc);
        }
    }
    return true;
}
bool CombatExecutor::hit_actor(ActorId source,ActorId target){
    const auto a=actors_.index_of(source),b=actors_.index_of(target);
    return a&&b&&resolve_hit(*a,*b);
}
double CombatExecutor::elevation_delta(const ActorRuntime& source,const ActorRuntime& target)const noexcept{
    return planet_.height(target.pose.p)+target.height_+target.support_offset_m
          -planet_.height(source.pose.p)-source.height_-source.support_offset_m;
}
// 按当前高差换算可用的水平射程。踏步预算仍以地表米数计算。
static double approach_gap(double surface_distance,double elevation,double range)noexcept{
    return surface_distance-std::sqrt(std::max(0.,range*range-elevation*elevation));
}
// 玩家可采集；所有持武器角色共用选敌、接敌与命中执行。
void CombatExecutor::select_melee_target(ActorId source,ActorId locked_id){
    const auto source_index=actors_.index_of(source);if(!source_index)return;
    auto& owner=actors_[*source_index];if(!owner.combat)return;
    auto& combat=*owner.combat;
    const auto& pose=owner.pose;
    const double range=action_system_.attack_range(owner);
    const auto main=combat.attack_gear_;
    const double stop_distance=weapon_system_.profile(main).attack->approach_distance_m;
    const bool tool=owner.session&&weapon_system_.gathers(main,ability_system_);
    if(tool&&!locked_id){
        combat.gather_target_=find_gather_target(owner,std::nullopt,true);
    }
    bool rear_target=false;
    double best_distance=std::numeric_limits<double>::infinity();
    double best_angle=std::numeric_limits<double>::infinity();
    for(auto i:spatial_system_.actors_near(pose.p,std::max(range,config_.melee_assist_range_m),actors_.size())){
        if(i==*source_index)continue;
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||(locked_id&&actor.id!=locked_id)||!action_system_.can_attack(owner.id,actor.id))continue;
        const auto d=distance(pose.p,actor.pose.p);
        const double elevation=elevation_delta(owner,actor);
        const double separation=std::hypot(d,elevation);
        // 辅助范围内可以踏步出手，伤害仍由落刀判定。
        if(separation>std::max(range,config_.melee_assist_range_m))continue;
        ++combat.attack_debug_.near_targets;
        if(!visible(pose.p,actor.pose.p)){++combat.attack_debug_.selection_occluded;continue;}
        const auto direction=d<.001?pose.f:toward(pose.p,actor.pose.p);
        const auto angle=angular(pose.f,direction)*180/std::numbers::pi;
        const bool close_behind=owner.session&&!locked_id&&separation<=range&&angle>90.;
        if(!close_behind&&(rear_target||combat.gather_target_))continue;
        if(!close_behind&&owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&!locked_id&&angle>config_.attack_assist_angle_deg){++combat.attack_debug_.selection_angle;continue;}
        // 搜索角度筛选候选，按包含高差的实际间距排序。
        if(close_behind==rear_target&&(separation>best_distance||(separation==best_distance&&angle>=best_angle)))continue;
        rear_target=close_behind;
        best_distance=separation;
        best_angle=angle;
        combat.melee_target_=actor.id;
        combat.attack_debug_.target_id=actor.id;combat.attack_debug_.target_distance_m=d;
        combat.swing_from_=pose.f;
        combat.swing_toward_=direction;
        // 留少量落刀余量，避免球面距离的舍入误差造成边界挥空。
        combat.melee_step_m_=!owner.height_&&(!owner.control||!owner.control->walk_)&&separation>stop_distance?approach_gap(d,elevation,stop_distance)+0.01:0.;
    }
    // 候选比较完成后再回身，保证所有方向都相对起手时的朝向。
    if(rear_target){
        combat.gather_target_.reset();
        owner.pose.f=combat.swing_from_=combat.swing_toward_;
    }
}
std::optional<size_t> CombatExecutor::find_gather_target(const ActorRuntime& actor,std::optional<uint32_t> kind,bool directional)const{
    double nearest=config_.reach;std::optional<size_t> best;
    for(auto i:spatial_system_.resources_near(actor.pose.p,config_.reach,resources_.size())){
        const auto& node=resources_[i];
        if(node.ready>0||(kind&&node.kind!=*kind)||(directional&&!effects_.can_gather(effects_.user,actor,node)))continue;
        const auto d=distance(actor.pose.p,node.p);
        if(d<=nearest){best=i;nearest=d;}
    }
    return best;
}
void CombatExecutor::execute_effect(const AbilityEffect& effect){
    switch(effect.kind){
        case AbilityEffectKind::select_target:select_melee_target(effect.source,effect.target);break;
        case AbilityEffectKind::launch_projectile:loose_arrow(effect.source,effect.charge);break;
        case AbilityEffectKind::gather_resource:{
            const auto actor=actors_.index_of(effect.source);if(!actor||!actors_[*actor].session)return;
            if(const auto target=find_gather_target(actors_[*actor],effect.resource_kind,false))effects_.collect(effects_.user,actors_[*actor],*target);
            else effects_.say(effects_.user,NAUTILUS_RESOURCE_MISSING);
            break;
        }
    }
}
void CombatExecutor::execute_active(ActorRuntime& owner,const AbilityTick& tick){
    if(!tick.active_window||!owner.combat||owner.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION||
       owner.state.body().timeline.serial()!=tick.serial)return; // 中断或连段后旧区间失效
    auto& combat=*owner.combat;
    const auto source=actors_.index_of(owner.id);if(!source)return;
    switch(tick.execution.kind){
        case AbilityKind::projectile:
            loose_arrow(owner.id,1.); // 发射入口自身保证同一动作只提交一次
            break;
        case AbilityKind::gather:
            // 采集目标一旦选定，本次能力只能采集；失效时不转为攻击或重复发放资源。
            if(!combat.attack_resolved_){
                combat.attack_resolved_=true;
                if(combat.gather_target_&&*combat.gather_target_<resources_.size()&&effects_.can_gather(effects_.user,owner,resources_[*combat.gather_target_]))
                    effects_.collect(effects_.user,owner,*combat.gather_target_);
                else if(owner.id==actors_.player().id)effects_.say(effects_.user,NAUTILUS_RESOURCE_MISSING);
            }
            break;
        case AbilityKind::melee:
            if(pose_sampler_){
                const double end=combat.attack_windup_+combat.attack_active_;
                sampled_sweep(owner,std::clamp(tick.previous,combat.attack_windup_,end),std::clamp(tick.elapsed,combat.attack_windup_,end));
                if(owner.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION)return;
                if(tick.elapsed>=end-1e-9&&!combat.attack_landed_&&!combat.attack_resolved_)effects_.say(effects_.user,NAUTILUS_MISS);
                if(tick.elapsed>=end-1e-9)combat.attack_resolved_=true;
            }else if(!combat.attack_resolved_){
                combat.attack_resolved_=true;
                const auto target=action_system_.melee_target_index(owner);
                if(target&&actors_[*target].mode!=NAUTILUS_REST&&resolve_hit(*source,*target))return;
                if(owner.id==actors_.player().id)effects_.say(effects_.user,NAUTILUS_MISS);
            }
            break;
        default:break;
    }
}
ActorAbilityPort CombatExecutor::simulation_port() noexcept {
    return {this,
        [](void* u,ActorRuntime& actor,const AbilityExecution& active,double dt,double speed){
            return static_cast<CombatExecutor*>(u)->prepare_weapon_step(actor,active,dt,speed);
        },
        [](void* u,ActorRuntime& actor,const AbilityTick& tick,bool approaching){
            static_cast<CombatExecutor*>(u)->commit_weapon_step(actor,tick,approaching);
        }
    };
}
bool CombatExecutor::prepare_weapon_step(ActorRuntime& owner,const AbilityExecution& active,double dt,double speed){
    if(!owner.combat)return false;
    if(active.tracks_direction()&&active.gear&&(!owner.combat->attack_resolved_||active.kind==AbilityKind::aim))
        update_action_direction(owner,active,action_origin(owner,active));
    if(!active.is_weapon()||owner.status.staggered())return false;
    // 自动接敌暂保留原权威查询和实际移动顺序；不在此推进动作时间线。
    auto& player=owner;auto& combat=*owner.combat;
    bool approaching=false;
    if(combat.melee_step_m_>0&&action_system_.melee_target_index(owner)&&action_system_.attack_remaining(owner)>0){
        const auto& target=actors_[*action_system_.melee_target_index(owner)];
        const double stop_distance=weapon_system_.profile(combat.attack_gear_).attack->approach_distance_m;
        const double gap=approach_gap(distance(player.pose.p,target.pose.p),elevation_delta(owner,target),stop_distance);
        if((!owner.control||!owner.control->walk_)&&!owner.height_&&gap>0&&target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)<=std::max(config_.melee_assist_range_m,action_system_.attack_range(owner))&&visible(player.pose.p,target.pose.p)){
            // 接敌使用行走速度与行走动画；受阻或走完本次步长后开始挥击。
            const double approach_speed=(owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS)?speed*std::clamp(gap/.6,.35,1.):speed;
            player.pose.f=toward(player.pose.p,target.pose.p);
            const auto from=player.pose.p;
            const double limit=std::min(gap+0.01,combat.melee_step_m_);
            if(approach_speed>0&&movement_system_.execute(player,ActorCommand::move(player.id),approach_speed*dt,dt,false,false,limit)){
                const double remaining=combat.melee_step_m_-distance(from,player.pose.p);
                combat.melee_step_m_=remaining>1e-6?remaining:0.;
                combat.swing_from_=player.pose.f;
                combat.swing_toward_=player.pose.f;
                approaching=true;
            }
        }
        if(!approaching){
            combat.melee_step_m_=0;
            combat.swing_from_=player.pose.f;
            if(distance(player.pose.p,target.pose.p)>.001)
                combat.swing_toward_=toward(player.pose.p,target.pose.p);
        }
    }
    return approaching;
}
void CombatExecutor::commit_weapon_step(ActorRuntime& owner,const AbilityTick& tick,bool approaching){
    auto& player=owner;auto& combat=*owner.combat;
    // 共享模拟器已推进动作；这里仅消费时间区间和权威效果。
    const auto before=tick.elapsed>tick.previous?combat.attack_windup_+combat.attack_recovery_-tick.previous:0.;
    if(!approaching&&before>combat.attack_recovery_&&action_system_.melee_target_index(owner)){
        // 按前摇进度转向出手时的方向，目标仍能在落刀前闪开。
        const double t=std::clamp(1-(action_system_.attack_remaining(owner)-combat.attack_recovery_)/combat.attack_windup_,0.,1.);
        Pose aim{player.pose.p,toward(player.pose.p,combat.swing_from_)};
        const auto dest=toward(aim.p,combat.swing_toward_);
        Pose right=aim;
        turn(right,std::numbers::pi/2);
        turn(aim,t*std::atan2(dot(right.f,dest),dot(aim.f,dest)));
        player.pose.f=aim.f;
    }
    execute_active(owner,tick);
}
bool CombatExecutor::advance_innate(ActorRuntime& a,double dt){
    // 动作域统一推进冲撞的准备、有效和恢复；这里只处理实际接触与移动结果。
    if(!action_system_.advance_innate(a,dt))return false;
    if(a.mode!=NAUTILUS_CHARGE||(action_system_.status_rules().hit_stun_pauses&&a.status.hit_stun>1e-9))return true;
    const auto target=actors_.index_of(a.target_id);const auto* ability=innate_ability(a.kind);
    if(!target||!ability)return true;
    if(distance(a.pose.p,actors_[*target].pose.p)<ability->contact_range_m&&hit_actor(a.id,a.target_id)){
        action_system_.finish_contact(a);return true;
    }
    if(!movement_system_.execute(a,ActorCommand::move(a.id),dt*config_.charge_speed,dt,false)){
        action_system_.finish_contact(a,true);return true;
    }
    if(!a.mode_remaining())action_system_.finish_contact(a);
    return true;
}
}
