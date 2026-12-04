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
    const bool player_target=b.id==actors_.player().id;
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
    const bool perfect_timing=defense&&defense->guard_held_&&!defense->perfect_guard_used_&&defense->guard_age_<=config_.perfect_guard_s+1e-9;
    const auto& guard_profile=weapon_system_.profile(action_system_.guard_gear(b)).guard;
    const double block_cost=guard_profile?(perfect_timing?guard_profile->perfect_stamina:guard_profile->stamina):0.;
    const auto incoming=arrow?scale(arrow->flight.direction,-1):sub(a.pose.p,b.pose.p);
    bool blocking=guard_available(b,incoming);
    Vec3 guard_contact{};bool guard_geometry=false;
    if(blocking&&shield_tested){
        guard_geometry=shield_contact!=nullptr;blocking=guard_geometry;
        if(shield_contact)guard_contact=*shield_contact;
    }else if(blocking&&pose_sampler_){
        // 自身冲撞使用实际运动路径代理；武器/箭矢已经在各自扫掠中检测盾面。
        const auto shape=guard_shape(b,incoming);
        const Segment path{add(ground(a),scale(a.pose.p,a.height_+geometry_.charge_height)),
            add(ground(b),scale(b.pose.p,b.height_+geometry_.guard_height))};
        const auto t=shape?segment_box(path,shape->first,shape->second,geometry_.charge_radius):std::nullopt;
        guard_geometry=t.has_value();blocking=guard_geometry;
        if(t)guard_contact=add(path.a,scale(sub(path.b,path.a),*t));
    }else if(blocking&&shield_query_){
        const nautilus_shield_request request{a.id,b.id,a.pose.p,b.pose.p,b.pose.f,b.height_,action_system_.guard_gear(b),b.kind};
        const auto query=shield_query_(shield_user_,&request,&guard_contact);
        require(query==0||query==1,"shield geometry provider failed");
        guard_geometry=query==1&&std::isfinite(guard_contact.x)&&std::isfinite(guard_contact.y)&&std::isfinite(guard_contact.z);
        blocking=guard_geometry;
    }
    const bool perfect=blocking&&perfect_timing;
    const auto angle=dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi;
    const auto height=std::abs(a.height_-b.height_);
    co::AttackInput input{{contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,contact?1u:0u,static_cast<float>(std::hypot(dist,height)),static_cast<float>(angle),combat_system_.roll()},
        {arrow?arrow->attack:source.effective_attributes.attack,combat_system_.roll()},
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
        action_system_.spend_stamina(b,block_cost);
        if(perfect){
            // 完美格挡不扣血，打断冲撞者，且每次举盾仅能触发一次。
            defense->perfect_guard_used_=true;b.status.guard_stun=0;defense->counter_left_=config_.perfect_counter_window_s;
            if(innate)a.set_mode(NAUTILUS_STUNNED,config_.perfect_guard_stun_s);
            else if(!arrow){action_system_.cancel_attack(a);a.status.hit_stun=config_.perfect_guard_stun_s;}
        }else{action_system_.apply_guard_stun(b,config_.guard_stun_s*impact_scale);defense->counter_left_=config_.counter_window_s;}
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
                    animal.set_mode(NAUTILUS_RETURN,0);
                }
            }
            effects_.say(effects_.user,NAUTILUS_RESPAWN);
        }
        else{
            // 死亡位置保留到重生，不再瞬移回巢；死亡不继续执行硬直位移。
            b.status.hit_stun=b.status.push_remaining_m=b.status.push_remaining_s=0;
            b.set_mode(NAUTILUS_REST,config_.rest);effects_.say(effects_.user,NAUTILUS_ANIMAL_REST);
        }
    }else if(player_target)effects_.say(effects_.user,result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.kind==NAUTILUS_RABBIT){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.set_mode(NAUTILUS_FLEE,1.2);effects_.say(effects_.user,NAUTILUS_RABBIT_FLEE);
    }else if(innate_ability(b.kind)&&!action_system_.preferred_attack_gear(b)&&((impact_flags&NAUTILUS_IMPACT_STAGGER)||b.mode==NAUTILUS_IDLE)){
        // 硬直冷却内的轻击不会重新开始已在执行的反击前摇或冲撞。
        effects_.prepare_npc(effects_.user,b.id,a.id);
    }
    return true;
}
bool CombatExecutor::hit_actor(ActorId source,ActorId target){
    const auto a=actors_.index_of(source),b=actors_.index_of(target);
    return a&&b&&resolve_hit(*a,*b);
}
// 玩家可采集；所有持武器角色共用选敌、接敌与命中执行。
void CombatExecutor::select_melee_target(ActorId source,ActorId locked_id){
    const auto source_index=actors_.index_of(source);if(!source_index)return;
    auto& owner=actors_[*source_index];if(!owner.combat)return;
    auto& combat=*owner.combat;
    const auto& pose=owner.pose;
    const double range=action_system_.attack_range(owner);
    const auto main=combat.attack_gear_;
    const bool tool=owner.id==actors_.player().id&&weapon_system_.gathers(main,ability_system_);
    if(tool&&!locked_id){
        double nearest=config_.reach;
        for(auto i:spatial_system_.resources_near(pose.p,config_.reach,resources_.size())){
            const auto& node=resources_[i];
            if(!effects_.can_gather(effects_.user,node))continue;
            const auto d=distance(pose.p,node.p);
            if(d<=nearest){combat.gather_target_=i;nearest=d;}
        }
        if(combat.gather_target_)return;
    }
    // 朝向相近（同一 5° 区间）时选择距离较近的目标。
    int best_band=std::numeric_limits<int>::max();
    double best_distance=0;
    bool best_in_reach=false;
    for(auto i:spatial_system_.actors_near(pose.p,std::max(range,config_.melee_assist_range_m),actors_.size())){
        if(i==*source_index)continue;
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||(locked_id&&actor.id!=locked_id)||!action_system_.can_attack(owner.id,actor.id))continue;
        const auto d=distance(pose.p,actor.pose.p);
        const double separation=std::hypot(d,owner.height_-actor.height_);
        const bool in_reach=separation<=range;
        // 辅助范围内可以踏步出手，伤害仍由落刀判定。
        if(separation>std::max(range,config_.melee_assist_range_m))continue;
        ++combat.attack_debug_.near_targets;
        if(!visible(pose.p,actor.pose.p)){++combat.attack_debug_.selection_occluded;continue;}
        const auto direction=d<.001?pose.f:toward(pose.p,actor.pose.p);
        const auto angle=angular(pose.f,direction)*180/std::numbers::pi;
        if(owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS&&!locked_id&&angle>config_.attack_assist_angle_deg){++combat.attack_debug_.selection_angle;continue;}
        const int band=static_cast<int>(angle/5);
        if(action_system_.melee_target_index(owner)){
            if(best_in_reach&&!in_reach)continue;
            if(in_reach==best_in_reach&&(band>best_band||(band==best_band&&d>=best_distance)))continue;
        }
        best_in_reach=in_reach;
        best_band=band;
        best_distance=d;
        combat.melee_target_=actor.id;
        combat.attack_debug_.target_id=actor.id;combat.attack_debug_.target_distance_m=d;
        combat.swing_from_=pose.f;
        combat.swing_toward_=direction;
        // 留少量落刀余量，避免球面距离的舍入误差造成边界挥空。
        combat.melee_step_m_=!owner.height_&&d>range?d-range+0.01:0.;
    }
}
void CombatExecutor::sweep_attack(ActorRuntime& owner,double previous_s,double elapsed_s){
    if(pose_sampler_){sampled_sweep(owner,previous_s,elapsed_s);return;}
    // 原生专项测试可注入旧接触探针；客户端统一使用上面的挂点采样接口。
    const auto& player=owner;auto& combat=*owner.combat;
    const auto source=actors_.index_of(owner.id);if(!source)return;
    sweep_candidates_.clear();
    for(auto i:spatial_system_.actors_near(player.pose.p,action_system_.attack_range(owner),actors_.size())){
        if(i==*source)continue;
        const auto& a=actors_[i];
        if(a.mode==NAUTILUS_REST||!action_system_.can_attack(owner.id,a.id)||distance(player.pose.p,a.pose.p)>action_system_.attack_range(owner)||
           std::find(combat.attack_hits_.begin(),combat.attack_hits_.end(),a.id)!=combat.attack_hits_.end())continue;
        sweep_candidates_.push_back({a.id,a.pose.p,a.kind,a.height_});
    }
    ++combat.attack_debug_.sweep_calls;combat.attack_debug_.candidate_samples+=static_cast<uint32_t>(sweep_candidates_.size());
    if(sweep_candidates_.empty())return;
    sweep_contacts_.assign(sweep_candidates_.size(),{});
    nautilus_sweep_request request{player.pose.p,player.pose.f,owner.height_,previous_s,elapsed_s,
        combat.attack_windup_+combat.attack_recovery_,combat.attack_windup_,combat.attack_active_,combat.attack_gear_,uint32_t(combat.attack_heavy_),{},combat.attack_debug_.serial,owner.id,owner.kind};
    if(combat.attack_definition_)std::copy(combat.attack_definition_->animation.begin(),combat.attack_definition_->animation.end(),request.animation);
    // 提供者失败时明确失败，禁止退回数值扇形造成隔空伤害。
    require(weapon_sweep_(sweep_user_,&request,sweep_candidates_.data(),uint32_t(sweep_candidates_.size()),sweep_contacts_.data())==0,"weapon sweep provider failed");
    for(size_t j=0;j<sweep_candidates_.size();++j){
        const auto& contact=sweep_contacts_[j];
        if(!contact.hit)continue;
        ++combat.attack_debug_.geometry_contacts;
        const auto id=sweep_candidates_[j].id;
        if(!std::isfinite(contact.point.x)||!std::isfinite(contact.point.y)||!std::isfinite(contact.point.z)){++combat.attack_debug_.other_rejected;continue;}
        // 几何提供者只确认接触，业务再次校验存活、距离、视线并提交伤害。
        const auto found=actors_.index_of(id);
        if(!found||*found==*source||actors_[*found].mode==NAUTILUS_REST){++combat.attack_debug_.other_rejected;continue;}
        combat.attack_hits_.push_back(id);
        if(resolve_hit(*source,*found,&contact.point))combat.attack_landed_=true;
    }
}
void CombatExecutor::strike(ActorRuntime& owner){
    auto& combat=*owner.combat;const auto source=actors_.index_of(owner.id);if(!source)return;
    // 网页端的单次攻击命令没有瞄准射线，仍按其朝向和距离选敌。
    if(action_system_.has_projectile(combat.attack_gear_)){
        // 直接攻击指令也使用同一飞行投射物（无镜头时按目标/朝向发射）。
        loose_arrow(owner.id,1.);return;
    }
    if(combat.gather_target_&&effects_.can_gather(effects_.user,resources_[*combat.gather_target_])){
        effects_.collect(effects_.user,*combat.gather_target_);
        return;
    }
    if(action_system_.melee_target_index(owner)&&actors_[*action_system_.melee_target_index(owner)].mode!=NAUTILUS_REST&&resolve_hit(*source,*action_system_.melee_target_index(owner)))return;
    if(owner.id==actors_.player().id)effects_.say(effects_.user,NAUTILUS_MISS);

}
void CombatExecutor::update_player_attack(double dt,double speed){update_weapon_attack(actors_.player(),dt,speed);}
void CombatExecutor::update_weapon_attack(ActorRuntime& owner,double dt,double speed){
    if(!owner.combat||owner.status.staggered())return;
    auto& player=owner;auto& combat=*owner.combat;
    bool approaching=false;
    if(combat.melee_step_m_>0&&action_system_.melee_target_index(owner)&&action_system_.attack_remaining(owner)>0){
        const auto& target=actors_[*action_system_.melee_target_index(owner)];
        const double gap=distance(player.pose.p,target.pose.p)-action_system_.attack_range(owner);
        if((owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS))combat.attack_approach_s_+=dt;
        const bool within_budget=!(owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS)||combat.attack_approach_s_<=config_.attack_approach_max_s+1e-9;
        if(within_budget&&(!owner.control||!owner.control->walk_)&&!owner.height_&&gap>0&&target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)<=std::max(config_.melee_assist_range_m,action_system_.attack_range(owner))&&visible(player.pose.p,target.pose.p)){
            // 接敌使用行走速度与行走动画；受阻或走完本次步长后开始挥击。
            const double approach_speed=(owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS)?speed*std::clamp(gap/.6,.35,1.):speed;
            const double step=std::min({approach_speed*dt,gap+0.01,combat.melee_step_m_});
            player.pose.f=toward(player.pose.p,target.pose.p);
            if(step>0&&movement_system_.execute(player,ActorCommand::move(player.id),step,false)){
                combat.melee_step_m_=std::max(0.,combat.melee_step_m_-step);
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
    // 先推进准备阶段；释放后的正式攻击从下一固定步继续，准备阶段绝不提交命中。
    const bool was_preparing=(owner.state.body().timeline.id()==NAUTILUS_ATTACK_PRESS);
    if(was_preparing)action_system_.update_attack_prepare(owner,dt,approaching);
    const auto before=was_preparing?0.:action_system_.attack_remaining(owner);
    if(!was_preparing&&owner.state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION)owner.state.body().timeline.advance(dt,approaching);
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
    if(!approaching&&before>0&&action_system_.attack_remaining(owner)<=combat.attack_recovery_+1e-9){
        // 采集与无引擎近战参考实现单次结算；Godot 近战在有效窗口连续扫掠。
        if((pose_sampler_||weapon_sweep_)&&!action_system_.has_projectile(combat.attack_gear_)&&!combat.gather_target_){
            const double duration=combat.attack_windup_+combat.attack_recovery_;
            const double end=combat.attack_windup_+combat.attack_active_;
            const double previous=duration-before,elapsed=duration-action_system_.attack_remaining(owner);
            if(previous<end-1e-9&&elapsed>=combat.attack_windup_-1e-9)
                sweep_attack(owner,std::clamp(previous,combat.attack_windup_,end),std::clamp(elapsed,combat.attack_windup_,end));
            if(owner.state.body().timeline.id()!=NAUTILUS_PRIMARY_ACTION)return;
            if(elapsed>=end-1e-9&&!combat.attack_landed_&&!combat.attack_resolved_)effects_.say(effects_.user,NAUTILUS_MISS);
            if(elapsed>=end-1e-9)combat.attack_resolved_=true;
        }else if(!combat.attack_resolved_){combat.attack_resolved_=true;strike(owner);}
    }
}
void CombatExecutor::finish_player_attack(bool pending_weapon){finish_weapon_attack(actors_.player(),pending_weapon);}
void CombatExecutor::finish_weapon_attack(ActorRuntime& owner,bool pending_weapon){
    if(!owner.combat)return;
    const auto& player=owner;auto& combat=*owner.combat;
    // 在完成本固定步后开启下一段，避免快照在两段之间出现一帧待机。
    if(owner.state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION&&owner.state.body().timeline.complete()){
        combat.attack_debug_.status=NAUTILUS_DEBUG_FINISHED;
        if(action_system_.melee_target_index(owner))combat.attack_debug_.target_distance_m=distance(player.pose.p,actors_[*action_system_.melee_target_index(owner)].pose.p);
        combat.last_attack_debug_=combat.attack_debug_;
        owner.state.body().timeline.finish();
        if(pending_weapon)action_system_.clear_attack_buffer(owner);
        else action_system_.consume_buffered_attack(owner);
        if(!pending_weapon&&!owner.state.body().timeline.active()&&combat.attack_input_held_&&!action_system_.buffered_dodge(owner)){
            if(!action_system_.begin_attack_prepare(owner,combat.attack_press_target_,true))action_system_.clear_attack_input(owner);
        }
    }
}
bool CombatExecutor::update_npc_weapon(ActorRuntime& actor,double dt){
    if(actor.id==actors_.player().id||actor.mode==NAUTILUS_REST||(!actor.control&&!action_system_.preferred_attack_gear(actor)))return false;
    actor.enable_weapon_control();
    action_system_.tick_actor_status(actor,dt);
    action_system_.process_action_requests(actor,dt);
    action_system_.update_switch(actor,dt);
    const double speed=movement_system_.update_actor(actor,dt,action_system_,action_system_.has_projectile(action_system_.movement_attack_gear(actor)));
    if(!actor.status.staggered())update_weapon_attack(actor,dt,speed);
    finish_weapon_attack(actor,actor.pending_item!=0);
    return true;
}
double CombatExecutor::npc_weapon_range(const ActorRuntime& actor)const noexcept{
    const auto gear=action_system_.preferred_attack_gear(actor);
    return actor.id!=actors_.player().id?weapon_system_.range(gear):0.;
}
bool CombatExecutor::advance_innate(ActorRuntime& a,double dt){
    // AI 选择目标与追击；自身能力的前摇、接触命中、收招由战斗执行器负责。
    if(a.mode!=NAUTILUS_WINDUP&&a.mode!=NAUTILUS_CHARGE&&a.mode!=NAUTILUS_RECOVER&&a.mode!=NAUTILUS_STUNNED)return false;
    if(a.mode==NAUTILUS_RECOVER||a.mode==NAUTILUS_STUNNED){
        if(!a.mode_remaining())a.set_mode(NAUTILUS_CHASE);
        return true;
    }
    const auto target=actors_.index_of(a.target_id);
    const auto* ability=innate_ability(a.kind);
    if(!target||!ability||!action_system_.can_attack(a.id,a.target_id)){a.set_mode(NAUTILUS_IDLE);return true;}
    if(a.mode==NAUTILUS_WINDUP&&!a.mode_remaining())a.set_mode(NAUTILUS_CHARGE,ability->active_s);
    if(a.mode==NAUTILUS_CHARGE){
        if(distance(a.pose.p,actors_[*target].pose.p)<ability->contact_range_m&&hit_actor(a.id,a.target_id)){
            if(a.mode==NAUTILUS_CHARGE)a.set_mode(NAUTILUS_RECOVER,ability->recovery_s);
            return true;
        }
        if(!movement_system_.execute(a,ActorCommand::move(a.id),dt*config_.charge_speed,false)){
            a.set_mode(NAUTILUS_STUNNED,2);return true;
        }
        if(!a.mode_remaining())a.set_mode(NAUTILUS_RECOVER,ability->recovery_s);
    }
    return true;
}
}
