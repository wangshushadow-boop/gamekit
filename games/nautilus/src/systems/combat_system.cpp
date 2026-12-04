#include "nautilus/systems/combat_executor.hpp"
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
    bow_rule_=value(co::load_template(root/"templates/combat/bow.yaml")).rule;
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
bool CombatExecutor::resolve_hit(size_t from,size_t to,const Vec3* contact,const Arrow* arrow){
    // Nautilus 野生生物互为中立：结算入口兜底禁止 NPC 对 NPC 造成伤害。
    if(from==to||(from!=0&&to!=0))return false;
    auto& a=actors_[from];auto& b=actors_[to];
    const auto source=value(characters_.get_snapshot(a.id)),target=value(characters_.get_snapshot(b.id));
    if(!source.alive||!target.alive){if(from==0)++combat_state().attack_debug_.other_rejected;return false;}
    const auto dist=distance(a.pose.p,b.pose.p);
    // 闪避无敌仅在配置的起始窗口内生效，AI 仍继续冲撞。
    const auto target_tags=action_system_.actor_tags(b);
    if((target_tags&nautilus::action_tags::invulnerable)||(to==0&&player_actor().height_>config_.charge_height))return false;
    const auto gear=from==0?(arrow?arrow->gear:combat_state().attack_gear_):0u;
    const auto* innate=from!=0?innate_ability(a.kind):nullptr;
    if(from!=0&&!innate)return false;
    const auto impact_scale=innate?innate->impact_scale:(arrow?arrow->impact_scale:combat_state().attack_impact_scale_);
    auto attack_rule=from==0&&action_system_.has_projectile(gear)?combat_system_.bow_rule():combat_system_.normal_rule();
    if(from==0){
        if(!arrow)attack_rule.range_m=static_cast<float>(action_system_.attack_range());
        attack_rule.damage_multiplier*=static_cast<float>(arrow?arrow->damage_scale:combat_state().attack_damage_scale_);
    }
    if(innate)attack_rule.damage_multiplier*=static_cast<float>(innate->damage_scale);
    if(!arrow&&dist>attack_rule.range_m){if(from==0)++combat_state().attack_debug_.range_rejected;return false;}
    if(!arrow&&!visible(a.pose.p,b.pose.p)){if(from==0)++combat_state().attack_debug_.occluded_rejected;return false;}
    // 盾牌必须实际装备且体力足够；方向扇形先粗筛，Godot 再检测冲撞路径与盾面。
    const bool perfect_timing=to==0&&combat_state().guard_held_&&!combat_state().perfect_guard_used_&&combat_state().guard_age_<=config_.perfect_guard_s+1e-9;
    const double block_cost=perfect_timing?config_.perfect_guard_stamina:config_.guard_stamina;
    bool blocking=to==0&&player_actor().stance_==NAUTILUS_GUARD&&weapon_system_.profile(inventory_system_.worn(1)).guard&&
        target.stamina>=block_cost&&(dist<.001||angular(b.pose.f,toward(b.pose.p,a.pose.p))*180/std::numbers::pi<=config_.guard_half_angle_deg);
    Vec3 guard_contact{};bool guard_geometry=false;
    if(blocking&&shield_query_){
        const auto query=shield_query_(shield_user_,a.pose.p,b.pose.p,b.pose.f,player_actor().height_,&guard_contact);
        require(query==0||query==1,"shield geometry provider failed");
        guard_geometry=query==1&&std::isfinite(guard_contact.x)&&std::isfinite(guard_contact.y)&&std::isfinite(guard_contact.z);
        blocking=guard_geometry;
    }
    const bool perfect=blocking&&perfect_timing;
    const auto angle=dist<.001?0.:angular(a.pose.f,toward(a.pose.p,b.pose.p))*180/std::numbers::pi;
    const auto height=from==0||to==0?player_actor().height_:0.;
    co::AttackInput input{{contact?COMBAT_HIT_EXTERNAL:COMBAT_HIT_GEOMETRY,contact?1u:0u,static_cast<float>(std::hypot(dist,height)),static_cast<float>(angle),combat_system_.roll()},
        {arrow?arrow->attack:source.effective_attributes.attack,combat_system_.roll()},
        {target.effective_attributes.defense,0,blocking?1.f:0.f,static_cast<float>(perfect?0.:config_.guard_damage_factor),0}};
    co::AttackResult result{};
    require(co::resolve_attack(attack_rule,input,result)==COMBAT_OK,"combat resolve");
    if(!result.hit){if(from==0)++combat_state().attack_debug_.other_rejected;return false;}
    if(from==0&&!arrow)++combat_state().attack_debug_.applied_hits;
    co::EffectResult effect{};
    require(co::calculate_effect({target.health,target.effective_attributes.max_health,-result.final_damage},effect)==COMBAT_OK,"combat effect");
    const auto change=value(characters_.apply_health_delta(b.id,effect.applied_delta));
    const float damage=std::max(0.f,target.health-change.health);
    const auto direction=arrow?toward(b.pose.p,arrow->flight.direction):dist>.001?scale(toward(b.pose.p,a.pose.p),-1):toward(b.pose.p,a.pose.f);
    const Vec3* impact_point=contact?contact:(result.blocked&&guard_geometry?&guard_contact:nullptr);
    uint32_t impact_flags=(result.blocked?NAUTILUS_IMPACT_BLOCKED:0u)|
        (result.critical?NAUTILUS_IMPACT_CRITICAL:0u)|(change.died?NAUTILUS_IMPACT_KILLED:0u)|
        (from==0&&!arrow&&combat_state().attack_heavy_?NAUTILUS_IMPACT_HEAVY:0u)|(from==0&&!arrow&&combat_state().attack_counter_?NAUTILUS_IMPACT_COUNTER:0u)|
        (impact_point?NAUTILUS_IMPACT_CONTACT:0u)|(result.blocked&&perfect?NAUTILUS_IMPACT_PERFECT_GUARD:0u);
    if(to==0&&result.blocked&&!change.died){
        action_system_.spend_stamina(block_cost);
        if(perfect){
            // 完美格挡不扣血，打断冲撞者，且每次举盾仅能触发一次。
            combat_state().perfect_guard_used_=true;player_actor().status.guard_stun=0;combat_state().counter_left_=config_.perfect_counter_window_s;
            a.set_mode(NAUTILUS_STUNNED,config_.perfect_guard_stun_s);
        }else{action_system_.apply_guard_stun(config_.guard_stun_s*impact_scale);combat_state().counter_left_=config_.counter_window_s;}
    }
    // 玩家有效攻击可以施加动物硬直/击退；格挡、零伤害和死亡不施加。
    if(from==0&&to!=0&&damage>0&&!result.blocked&&!change.died)
        b.status.poise_damage+=impact_scale;
    const double poise=(b.kind==NAUTILUS_RABBIT?config_.rabbit_poise:config_.beast_poise)*
        ((target_tags&nautilus::action_tags::poise_boosted)?config_.charge_poise_scale:1.);
    if(from==0&&to!=0&&damage>0&&!result.blocked&&!change.died&&!(target_tags&nautilus::action_tags::super_armor)&&b.status.hit_stun_cooldown<=0&&b.status.poise_damage+1e-9>=poise){
        b.status.poise_damage=0;
        b.status.hit_stun=config_.hit_stun_s*impact_scale;
        b.status.hit_stun_cooldown=std::max(config_.hit_stun_cooldown_s,b.status.hit_stun);
        b.status.push_remaining_m=config_.knockback_m*impact_scale;
        b.status.push_remaining_s=config_.knockback_s*impact_scale;b.status.push_direction=direction;
        impact_flags|=NAUTILUS_IMPACT_STAGGER;
    }
    // 在死亡重生或位移之前捕获命中地点和实例 ID；表现端只消费一次，不参与伤害计算。
    combat_system_.record_impact({0,universe_tick_,a.id,b.id,b.pose.p,direction,impact_point?*impact_point:Vec3{},damage,
        impact_flags,a.kind,b.kind,from==0?gear:0u});
    if(change.died){
        // 死亡事件优先于所有动作组；已提交的命中事件仍保留。
        action_system_.clear_actor_actions(b);b.status.clear();
        if(to==0){
            effects_.respawn(effects_.user,0);
            for(auto& animal:actors_){
                if(innate_ability(animal.kind)&&animal.mode!=NAUTILUS_REST&&animal.mode!=NAUTILUS_IDLE){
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
    }else if(to==0)effects_.say(effects_.user,result.blocked?NAUTILUS_BLOCKED:NAUTILUS_HURT);
    else if(b.kind==NAUTILUS_RABBIT){
        b.pose.f=scale(toward(b.pose.p,a.pose.p),-1);b.set_mode(NAUTILUS_FLEE,1.2);effects_.say(effects_.user,NAUTILUS_RABBIT_FLEE);
    }else if((impact_flags&NAUTILUS_IMPACT_STAGGER)||b.mode==NAUTILUS_IDLE){
        // 硬直冷却内的轻击不会重新开始已在执行的反击前摇或冲撞。
        effects_.prepare_npc(effects_.user,to,from);
    }
    return true;
}
// 统一动作门禁：当前阶段、取消权限、体力与下一段定义只在业务层决策。
void CombatExecutor::select_melee_target(uint64_t locked_id){
    const auto& pose=actors_[0].pose;
    const double range=action_system_.attack_range();
    const auto main=inventory_system_.worn(0);
    const bool tool=weapon_system_.gathers(main,ability_system_);
    if(tool&&!locked_id){
        double nearest=config_.reach;
        for(auto i:spatial_system_.resources_near(pose.p,config_.reach,resources_.size())){
            const auto& node=resources_[i];
            if(!effects_.can_gather(effects_.user,node))continue;
            const auto d=distance(pose.p,node.p);
            if(d<=nearest){combat_state().gather_target_=i;nearest=d;}
        }
        if(combat_state().gather_target_)return;
    }
    // 朝向相近（同一 5° 区间）时选择距离较近的目标。
    int best_band=std::numeric_limits<int>::max();
    double best_distance=0;
    bool best_in_reach=false;
    for(auto i:spatial_system_.actors_near(pose.p,config_.melee_assist_range_m,actors_.size())){
        if(i==0)continue;
        const auto& actor=actors_[i];
        if(actor.mode==NAUTILUS_REST||(locked_id&&actor.id!=locked_id))continue;
        const auto d=distance(pose.p,actor.pose.p);
        const double separation=std::hypot(d,player_actor().height_);
        const bool in_reach=separation<=range;
        // 辅助范围内可以踏步出手，伤害仍由落刀判定。
        if(separation>config_.melee_assist_range_m)continue;
        ++combat_state().attack_debug_.near_targets;
        if(!visible(pose.p,actor.pose.p)){++combat_state().attack_debug_.selection_occluded;continue;}
        const auto direction=d<.001?pose.f:toward(pose.p,actor.pose.p);
        const auto angle=angular(pose.f,direction)*180/std::numbers::pi;
        if(action_system_.preparing_attack()&&!locked_id&&angle>config_.attack_assist_angle_deg){++combat_state().attack_debug_.selection_angle;continue;}
        const int band=static_cast<int>(angle/5);
        if(action_system_.melee_target_index()){
            if(best_in_reach&&!in_reach)continue;
            if(in_reach==best_in_reach&&(band>best_band||(band==best_band&&d>=best_distance)))continue;
        }
        best_in_reach=in_reach;
        best_band=band;
        best_distance=d;
        combat_state().melee_target_=actor.id;
        combat_state().attack_debug_.target_id=actor.id;combat_state().attack_debug_.target_distance_m=d;
        combat_state().swing_from_=pose.f;
        combat_state().swing_toward_=direction;
        // 留少量落刀余量，避免球面距离的舍入误差造成边界挥空。
        combat_state().melee_step_m_=!player_actor().height_&&d>range?d-range+0.01:0.;
    }
}
void CombatExecutor::sweep_attack(double previous_s,double elapsed_s){
    // 每个有效固定步收集近邻；锁定只控制接敌方向，不禁止刀刃横扫其他敌人。
    const auto& player=actors_[0];
    sweep_candidates_.clear();
    for(auto i:spatial_system_.actors_near(player.pose.p,action_system_.attack_range(),actors_.size())){
        if(i==0)continue;
        const auto& a=actors_[i];
        if(a.mode==NAUTILUS_REST||distance(player.pose.p,a.pose.p)>action_system_.attack_range()||
           std::find(combat_state().attack_hits_.begin(),combat_state().attack_hits_.end(),a.id)!=combat_state().attack_hits_.end())continue;
        sweep_candidates_.push_back({a.id,a.pose.p,a.kind});
    }
    ++combat_state().attack_debug_.sweep_calls;combat_state().attack_debug_.candidate_samples+=static_cast<uint32_t>(sweep_candidates_.size());
    if(sweep_candidates_.empty())return;
    sweep_contacts_.assign(sweep_candidates_.size(),{});
    nautilus_sweep_request request{player.pose.p,player.pose.f,player_actor().height_,previous_s,elapsed_s,
        combat_state().attack_windup_+combat_state().attack_recovery_,combat_state().attack_windup_,combat_state().attack_active_,combat_state().attack_gear_,uint32_t(combat_state().attack_heavy_),{},combat_state().attack_debug_.serial};
    if(combat_state().attack_definition_)std::copy(combat_state().attack_definition_->animation.begin(),combat_state().attack_definition_->animation.end(),request.animation);
    // 提供者失败时明确失败，禁止退回数值扇形造成隔空伤害。
    require(weapon_sweep_(sweep_user_,&request,sweep_candidates_.data(),uint32_t(sweep_candidates_.size()),sweep_contacts_.data())==0,"weapon sweep provider failed");
    for(size_t j=0;j<sweep_candidates_.size();++j){
        const auto& contact=sweep_contacts_[j];
        if(!contact.hit)continue;
        ++combat_state().attack_debug_.geometry_contacts;
        const auto id=sweep_candidates_[j].id;
        if(!std::isfinite(contact.point.x)||!std::isfinite(contact.point.y)||!std::isfinite(contact.point.z)){++combat_state().attack_debug_.other_rejected;continue;}
        // 几何提供者只确认接触，业务再次校验存活、距离、视线并提交伤害。
        const auto found=actors_.index_of(id);
        if(!found||!*found||actors_[*found].mode==NAUTILUS_REST){++combat_state().attack_debug_.other_rejected;continue;}
        combat_state().attack_hits_.push_back(id);
        if(resolve_hit(0,*found,&contact.point))combat_state().attack_landed_=true;
    }
}
void CombatExecutor::strike(){
    // 网页端的单次攻击命令没有瞄准射线，仍按其朝向和距离选敌。
    if(action_system_.has_projectile(combat_state().attack_gear_)){
        auto targets=spatial_system_.actors_near(actors_[0].pose.p,action_system_.attack_range(),actors_.size());
        std::erase(targets,size_t{0});
        std::stable_sort(targets.begin(),targets.end(),[&](size_t a,size_t b){
            return distance(actors_[0].pose.p,actors_[a].pose.p)<distance(actors_[0].pose.p,actors_[b].pose.p);
        });
        for(auto i:targets)if(actors_[i].mode!=NAUTILUS_REST&&resolve_hit(0,i))return;
        effects_.say(effects_.user,NAUTILUS_MISS);
        return;
    }
    if(combat_state().gather_target_&&effects_.can_gather(effects_.user,resources_[*combat_state().gather_target_])){
        effects_.collect(effects_.user,resources_[*combat_state().gather_target_]);
        return;
    }
    if(action_system_.melee_target_index()&&actors_[*action_system_.melee_target_index()].mode!=NAUTILUS_REST&&resolve_hit(0,*action_system_.melee_target_index()))return;
    effects_.say(effects_.user,NAUTILUS_MISS);

}
void CombatExecutor::update_player_attack(double dt,double speed){
    auto& player=actors_[0];
    bool approaching=false;
    if(combat_state().melee_step_m_>0&&action_system_.melee_target_index()&&action_system_.attack_remaining()>0){
        const auto& target=actors_[*action_system_.melee_target_index()];
        const double gap=distance(player.pose.p,target.pose.p)-action_system_.attack_range();
        if(action_system_.preparing_attack())combat_state().attack_approach_s_+=dt;
        const bool within_budget=!action_system_.preparing_attack()||combat_state().attack_approach_s_<=config_.attack_approach_max_s+1e-9;
        if(within_budget&&!player_state().walk_&&!player_actor().height_&&gap>0&&target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)<=config_.melee_assist_range_m&&visible(player.pose.p,target.pose.p)){
            // 接敌使用行走速度与行走动画；受阻或走完本次步长后开始挥击。
            const double approach_speed=action_system_.preparing_attack()?speed*std::clamp(gap/.6,.35,1.):speed;
            const double step=std::min({approach_speed*dt,gap+0.01,combat_state().melee_step_m_});
            player.pose.f=toward(player.pose.p,target.pose.p);
            if(step>0&&movement_system_.execute(player,ActorCommand::move(player.id),step,false)){
                combat_state().melee_step_m_=std::max(0.,combat_state().melee_step_m_-step);
                combat_state().swing_from_=player.pose.f;
                combat_state().swing_toward_=player.pose.f;
                approaching=true;
            }
        }
        if(!approaching){
            combat_state().melee_step_m_=0;
            combat_state().swing_from_=player.pose.f;
            if(distance(player.pose.p,target.pose.p)>.001)
                combat_state().swing_toward_=toward(player.pose.p,target.pose.p);
        }
    }
    // 先推进准备阶段；释放后的正式攻击从下一固定步继续，准备阶段绝不提交命中。
    const bool was_preparing=action_system_.preparing_attack();
    if(was_preparing)action_system_.update_attack_prepare(dt,approaching);
    const auto before=was_preparing?0.:action_system_.attack_remaining();
    if(!was_preparing&&player_actor().state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION)player_actor().state.body().timeline.advance(dt,approaching);
    if(!approaching&&before>combat_state().attack_recovery_&&action_system_.melee_target_index()){
        // 按前摇进度转向出手时的方向，目标仍能在落刀前闪开。
        const double t=std::clamp(1-(action_system_.attack_remaining()-combat_state().attack_recovery_)/combat_state().attack_windup_,0.,1.);
        Pose aim{player.pose.p,toward(player.pose.p,combat_state().swing_from_)};
        const auto dest=toward(aim.p,combat_state().swing_toward_);
        Pose right=aim;
        turn(right,std::numbers::pi/2);
        turn(aim,t*std::atan2(dot(right.f,dest),dot(aim.f,dest)));
        player.pose.f=aim.f;
    }
    if(!approaching&&before>0&&action_system_.attack_remaining()<=combat_state().attack_recovery_+1e-9){
        // 采集与无引擎近战参考实现单次结算；Godot 近战在有效窗口连续扫掠。
        if(weapon_sweep_&&!action_system_.has_projectile(combat_state().attack_gear_)&&!combat_state().gather_target_){
            const double duration=combat_state().attack_windup_+combat_state().attack_recovery_;
            const double end=combat_state().attack_windup_+combat_state().attack_active_;
            const double previous=duration-before,elapsed=duration-action_system_.attack_remaining();
            if(previous<end-1e-9&&elapsed>=combat_state().attack_windup_-1e-9)
                sweep_attack(std::clamp(previous,combat_state().attack_windup_,end),std::clamp(elapsed,combat_state().attack_windup_,end));
            if(elapsed>=end-1e-9&&!combat_state().attack_landed_&&!combat_state().attack_resolved_)effects_.say(effects_.user,NAUTILUS_MISS);
            if(elapsed>=end-1e-9)combat_state().attack_resolved_=true;
        }else if(!combat_state().attack_resolved_){combat_state().attack_resolved_=true;strike();}
    }
}
void CombatExecutor::finish_player_attack(bool pending_weapon){
    const auto& player=actors_[0];
    // 在完成本固定步后开启下一段，避免快照在两段之间出现一帧待机。
    if(player_actor().state.body().timeline.id()==NAUTILUS_PRIMARY_ACTION&&player_actor().state.body().timeline.complete()){
        combat_state().attack_debug_.status=NAUTILUS_DEBUG_FINISHED;
        if(action_system_.melee_target_index())combat_state().attack_debug_.target_distance_m=distance(player.pose.p,actors_[*action_system_.melee_target_index()].pose.p);
        combat_state().last_attack_debug_=combat_state().attack_debug_;
        player_actor().state.body().timeline.finish();
        if(pending_weapon)action_system_.clear_attack_buffer();
        else action_system_.consume_buffered_attack();
        if(!pending_weapon&&!player_actor().state.body().timeline.active()&&combat_state().attack_input_held_&&!action_system_.buffered_dodge()){
            if(!action_system_.begin_attack_prepare(combat_state().attack_press_target_,true))action_system_.clear_attack_input();
        }
    }
}
}
