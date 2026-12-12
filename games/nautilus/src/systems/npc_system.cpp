#include "nautilus/core/timing.hpp"
#include "nautilus/systems/npc_system.hpp"
#include "nautilus/sphere.hpp"
#include "nautilus/systems/action_system.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include "gamekit/ai/template_loader.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
namespace ai=gamekit::ai;
void NpcSystem::load_rules(const std::filesystem::path& root){
    enemy_rule_=value(ai::load_template(root/"templates/ai/enemy.yaml")).rule;
    forage_rule_=value(ai::load_template(root/"templates/ai/forage.yaml")).rule;
    follow_rule_=value(ai::load_template(root/"templates/ai/follow.yaml")).rule;
    load_combat_tactics(YAML::LoadFile((root/"templates/ai/combat.yaml").string()));
}
void NpcSystem::load_combat_tactics(const YAML::Node& n,bool validate_only){
    require(n.IsMap()&&n.size()==17&&n["schema_version"].as<uint32_t>()==1,"NPC combat tactics schema");
    const auto number=[&](const char* key,double lo,double hi){
        const auto v=n[key].as<double>();
        require(std::isfinite(v)&&v>=lo&&v<=hi,"NPC combat tactics value");return v;
    };
    const double alert=number("alert_range_m",0,100),disengage=number("disengage_range_m",0,1000);
    require(disengage>alert,"人形敌人脱战距离必须大于发现距离");
    const NpcCombatTactics candidate{alert,disengage,number("min_chase_duration_s",0,3600),number("reaction_s",0,5),number("engage_fraction",.01,1),number("projectile_min_range_m",.01,100),
        number("melee_reach_bonus",0,100),number("projectile_close_penalty",0,100),number("approach_penalty_per_m",0,100),
        number("heavy_exposed_bonus",0,100),number("stamina_weight",0,100),number("switch_margin",0,100),
        number("switch_cooldown_s",0,60),number("defense_cooldown_s",0,60),number("threat_margin_m",0,100),number("max_retreat_s",0,10)};
    if(!validate_only)combat_tactics_=candidate;
}
std::optional<AttackChoice> NpcSystem::choose_attack(const AbilityOptions& options,double gap,bool exposed)const noexcept{
    std::optional<AttackChoice> best;
    const auto& c=combat_tactics_;
    for(const auto& candidate:options.attacks){
        if(!candidate.gear||!candidate.admissible||candidate.range_m<=0||candidate.duration_s<=0||
           candidate.stamina_cost>options.stamina+1e-6)continue;
        // 比较伤害效率、接敌代价、体力和机会窗口；不使用武器名称、类别或固定主通道。
        const std::array<ai::UtilityTerm,6> terms{{
            {candidate.damage_scale/std::max(.02,candidate.duration_s+candidate.hold_s),1},
            {candidate.stamina_cost/std::max(1.,options.stamina),-c.stamina_weight},
            {std::max(0.,gap-candidate.range_m*c.engage_fraction),-c.approach_penalty_per_m},
            {candidate.kind==AbilityKind::melee&&gap<=candidate.range_m*c.engage_fraction?1.:0.,c.melee_reach_bonus},
            {candidate.kind==AbilityKind::projectile?std::clamp(1-gap/c.projectile_min_range_m,0.,1.):0.,-c.projectile_close_penalty},
            {candidate.heavy&&exposed?1.:0.,c.heavy_exposed_bonus}
        }};
        double score=0;
        if(ai::score_behavior(terms,score)!=AI_OK)continue;
        // 严格大于：相同分数稳定选择先枚举项，避免每步抖动。
        if(!best||score>best->score+1e-9)best=AttackChoice{candidate,score};
    }
    return best;
}
ai::TargetResult NpcSystem::select_food(std::span<const ai::Candidate> candidates) const{
    ai::TargetResult result{};
    require(ai::select_target(forage_rule_,candidates,result)==AI_OK,"AI forage");
    return result;
}
ai::TargetResult NpcSystem::select_friend(const ai::Candidate& candidate) const{
    ai::TargetResult result{};
    require(ai::select_target(follow_rule_,std::span<const ai::Candidate>(&candidate,1),result)==AI_OK,"AI follow");
    return result;
}
uint32_t NpcSystem::choose_rabbit_action(bool food_available,bool follow_available) const{
    // 保持现有行为优先级：跟随 > 觅食 > 待机。
    const std::array<ai::ActionOption,3> options{{{0,1,0,0},{1,food_available?1u:0u,1,0},{2,follow_available?1u:0u,2,0}}};
    uint32_t action=0;
    require(ai::choose_action(options,action)==AI_OK,"AI choose rabbit action");
    return action;
}
// AI 负责选择行为，执行层推进 ActorRuntime 的共享动作时间线与运动。
void NpcSystem::prepare(const ActorCommand& command,const NpcEffects& effects){
    // 只提交攻击意图；动作系统统一选择武器能力或自身能力。
    if(const auto request=decode_ability_request(command);request&&effects.request_ability)effects.request_ability(effects.user,*request);
}
static bool sees(const NpcStep& step,const ActorRuntime& observer,Vec3 point){
    return in_enemy_view(observer.pose,point)&&step.spatial.perception_visible(observer.pose.p,point);
}

// 空间、视线和敌对关系来自宿主，目标选择与同分处理统一使用 AI 规则。
static ActorId acquire_enemy(NpcStep& step,const ActorRuntime& actor,double radius,const ai::Rule& rule){
    if(!step.effects.can_attack||radius<=0)return 0;
    radius=std::min(radius,double(rule.radius_m));
    std::vector<ai::Candidate> candidates;
    for(auto index:step.spatial.actors_near(actor.pose.p,radius,step.actors.size())){
        const auto& other=step.actors[index];
        const auto gap=step.spatial.distance(actor.pose.p,other.pose.p);
        if(gap>radius||!step.effects.can_attack(step.effects.user,actor.id,other.id)||!sees(step,actor,other.pose.p))continue;
        const auto forward=toward(actor.pose.p,other.pose.p);
        const auto angle=gap<1e-8?0.:std::acos(std::clamp(dot(actor.pose.f,forward),-1.,1.))*180/std::numbers::pi;
        const float threat=other.target_id==actor.id?1.f:0.f;
        candidates.push_back({other.id,float(gap),float(angle),threat,0,AI_VISIBLE|AI_ALIVE|AI_HOSTILE,0});
    }
    ai::TargetResult result{};
    require(ai::select_target(rule,candidates,result)==AI_OK,"AI enemy selection");
    return result.id;
}

// 同一目标持续计时，重获视线和重复受击不刷新最短追击时间。
static bool minimum_chase_elapsed(const NpcStep& step,ActorRuntime& a,double seconds){
    if(!a.pursuit.started)a.pursuit.started=step.tick;
    return double(step.tick-*a.pursuit.started)*motion_step_s>=seconds;
}

static void observe(NpcStep& step,ActorRuntime& a,const ActorRuntime& enemy){
    auto& m=a.pursuit;
    Pose clue=enemy.pose;
    if(m.target!=enemy.id)m={};
    if(!m.started)m.started=step.tick;
    if(m.target==enemy.id&&!m.lost){
        clue.f=step.spatial.distance(clue.p,m.clue.p)>.001?
            scale(toward(clue.p,m.clue.p),-1):m.clue.f;
    }
    m.target=enemy.id;m.clue=clue;m.observed=step.tick;m.lost.reset();
}

// 搜索只接收记忆和追击边界，不读取被遮挡目标的位置。
static bool search(NpcStep& step,ActorRuntime& a,double limit,bool may_disengage,Vec3& move){
    auto& m=a.pursuit;
    if(!m.target||m.target!=a.target_id){a.record_disengage("失去视线，无有效线索");return false;}
    const auto& spatial=step.spatial;
    const auto center=m.clue.p;
    const auto& c=step.config;
    const auto start_goal=[&](Vec3 goal){
        m.goal=goal;m.progress=a.pose.p;m.progress_tick=step.tick;
    };
    if(!m.lost){
        m.lost=step.tick;m.probe=0;start_goal(m.clue.p);
    }
    if(may_disengage&&double(step.tick-*m.lost)*motion_step_s>=c.enemy_search_duration_s){
        a.record_disengage(c.enemy_search_duration_s==0?"失去视线，搜索已关闭":"失去视线，搜索超时");
        return false;
    }
    // 每 0.2 秒接收附近同伴的新目击，不转发搜索者的推测，也不延长搜索时间。
    if(c.enemy_assist_range_m>0&&(step.tick-*m.lost)%10==0){
        const auto self=step.characters.get_snapshot(a.id);
        for(auto i:spatial.actors_near(a.pose.p,c.enemy_assist_range_m,step.actors.size())){
            const auto& ally=step.actors[i];
            const auto& sight=ally.pursuit;
            if(!ally.ai_controlled()||sight.lost||sight.target!=m.target||sight.observed<=m.observed||
               spatial.distance(a.pose.p,ally.pose.p)>c.enemy_assist_range_m||
               spatial.distance(center,sight.clue.p)>limit)continue;
            const auto stats=step.characters.get_snapshot(ally.id);
            if(!self||!stats||!stats.value.alive||stats.value.faction!=self.value.faction)continue;
            m.observed=sight.observed;
            if(spatial.distance(m.clue.p,sight.clue.p)>.3){
                m.clue=sight.clue;m.probe=0;start_goal(m.clue.p);
            }
        }
    }
    if(spatial.distance(a.pose.p,m.progress)>.1){m.progress=a.pose.p;m.progress_tick=step.tick;}
    if(spatial.distance(a.pose.p,m.goal)<.35||step.tick-m.progress_tick>=25||
       spatial.distance(center,m.goal)>limit){
        // 前方与左右两侧按实例错开顺序。无路可走则原地观察到超时。
        constexpr double angles[]={0.,1.57,-1.57};
        while(m.probe<3){
            Pose next=m.clue;
            turn(next,angles[(a.id%3+m.probe++)%3]);
            advance(next,std::min(c.enemy_search_radius_m,limit)/c.radius);
            if(spatial.distance(center,next.p)>limit||spatial.distance(a.pose.p,next.p)<.35||
               step.movement.water_at(next.p)||!spatial.visible(a.pose.p,next.p)||
               !spatial.can_approach(a.pose.p,next.p))continue;
            start_goal(next.p);
            move=toward(a.pose.p,next.p);return true;
        }
        return true;
    }
    move=toward(a.pose.p,m.goal);return true;
}

// 控制器只提交方向、米制步长和限距；不访问实际运动提交端口。
static void plan_move(ActorRuntime& actor,Vec3 direction,double speed,double dt,bool avoid,
    double limit=std::numeric_limits<double>::infinity(),MotionSource source=MotionSource::locomotion){
    actor.autonomous_motion={source,direction,speed*dt,dt,limit,false,avoid};
}
bool NpcSystem::update_beast_pursuit(NpcStep& step,size_t index,double dt){
    auto& beast=step.actors[index];
    const auto& c=step.config;
    if(beast.mode==NAUTILUS_RETURN){
        beast.ai_perceived=false;
        const double home_distance=step.spatial.distance(beast.pose.p,beast.nest.p);
        if(home_distance<=.3){
            beast.set_mode(NAUTILUS_IDLE);
        }else{
            plan_move(beast,toward(beast.pose.p,beast.nest.p),c.beast_chase_speed_mps,dt,true,home_distance);
        }
        return true;
    }
    if(beast.mode!=NAUTILUS_IDLE&&beast.mode!=NAUTILUS_CHASE){beast.ai_perceived=false;return false;}

    // 自身能力同样根据阵营关系选目标，不假定对手是本地玩家。
    auto target=step.actors.index_of(beast.target_id);
    const auto valid=[&](ActorId id){return step.effects.can_attack&&step.effects.can_attack(step.effects.user,beast.id,id);};
    if(target&&!valid(step.actors[*target].id))target.reset();
    if(!target&&beast.mode==NAUTILUS_CHASE){
        beast.record_disengage("目标失效或不可攻击");
        beast.set_mode(NAUTILUS_RETURN);return true;
    }
    if(!target||beast.mode==NAUTILUS_IDLE){
        target=step.actors.index_of(acquire_enemy(step,beast,c.beast_alert_range_m,enemy_rule_));
    }
    if(!target){beast.ai_perceived=false;return false;}
    const auto& enemy=step.actors[*target];
    const auto player=enemy.pose.p;
    const double gap=step.spatial.distance(beast.pose.p,player);
    if(beast.mode==NAUTILUS_IDLE&&gap>c.beast_alert_range_m){beast.ai_perceived=false;return false;}
    if(step.effects.can_attack&&!step.effects.can_attack(step.effects.user,beast.id,enemy.id)){
        if(beast.mode==NAUTILUS_CHASE){beast.record_disengage("目标不可攻击");beast.set_mode(NAUTILUS_RETURN);return true;}
        return false;
    }
    // 空闲选敌已验证视野；追击中每步重新检查朝向和遮挡。
    step.profiler.perception();beast.last_perception_tick=step.tick;
    beast.ai_player_visible=beast.mode==NAUTILUS_IDLE||sees(step,beast,player);
    beast.ai_perceived=true;beast.ai_observed_player=enemy.id;
    const bool may_disengage=minimum_chase_elapsed(step,beast,c.beast_min_chase_duration_s);
    if(!beast.ai_player_visible){
        beast.pursuit.blocked_since.reset();
        if(beast.mode==NAUTILUS_IDLE)return false;
        Vec3 move{};
        if(!search(step,beast,c.beast_leash_m,may_disengage,move))
            beast.set_mode(NAUTILUS_RETURN);
        else if(dot(move,move)>.1){
            plan_move(beast,move,c.beast_chase_speed_mps,dt,true);
        }
        return true;
    }
    if(may_disengage&&gap>c.beast_leash_m+1e-9){
        beast.record_disengage("与目标间距超过脱战距离");
        beast.set_mode(NAUTILUS_RETURN);
        return true;
    }
    observe(step,beast,enemy);
    if(gap<=c.beast_charge_start_m){
        beast.set_mode(NAUTILUS_CHASE);beast.target_id=enemy.id;
        beast.pursuit.blocked_since.reset();
        step.profiler.decision();prepare(AIController::attack(beast.id,enemy.id),step.effects);
    }else{
        if(beast.mode!=NAUTILUS_CHASE){step.profiler.decision();beast.set_mode(NAUTILUS_CHASE);beast.target_id=enemy.id;}
        auto& blocked=beast.pursuit.blocked_since;
        // 只读上一步实际接敌反馈，避免 AI 为探测碰撞而执行第二次物理。
        if(beast.motion_feedback.source==MotionSource::approach){
            if(beast.motion_feedback.moved)blocked.reset();
            else if(!blocked)blocked=step.tick?step.tick-1:0;
        }
        if(blocked&&may_disengage&&double(step.tick-*blocked)*motion_step_s>=c.enemy_search_duration_s){
            beast.record_disengage("追击持续受阻");beast.set_mode(NAUTILUS_RETURN);return true;
        }
        plan_move(beast,toward(beast.pose.p,player),c.beast_chase_speed_mps,dt,true,gap,MotionSource::approach);
    }
    return true;
}

// 每隔一段时间在巢穴周围选择新落点；受阻时等下次换向，避免逐帧来回转身。
static Vec3 roam_goal(NpcStep& step,ActorRuntime& a){
    if(a.ai_roam_tick&&step.tick<a.ai_roam_tick)return a.ai_roam_goal;
    std::minstd_rand rng(static_cast<uint32_t>(step.tick+a.id*7919));
    const auto random=[&](){return double(rng())/rng.max();};
    const double radius=a.kind==NAUTILUS_RABBIT?4.:a.kind==NAUTILUS_BEAST?7.:10.;
    a.ai_roam_tick=step.tick+100+rng()%125;
    a.ai_roam_goal=a.pose.p;
    for(int i=0;i<12;++i){
        Pose goal=a.nest;
        turn(goal,2*std::numbers::pi*random());
        advance(goal,radius*(.35+.65*random())/step.config.radius);
        if(step.spatial.distance(a.pose.p,goal.p)<1.5||step.movement.water_at(goal.p)||
           !step.spatial.visible(a.pose.p,goal.p)||!step.spatial.can_approach(a.pose.p,goal.p))continue;
        a.ai_roam_goal=goal.p;break;
    }
    return a.ai_roam_goal;
}
void NpcSystem::collect_weapon_intents(NpcStep& step){
    if(!step.effects.ability_options)return;
    const auto& c=step.config;const auto& tactics=combat_tactics_;
    const auto elapsed=[&](uint64_t last,double seconds){return !last||double(step.tick-last)*motion_step_s+1e-9>=seconds;};
    for(size_t index=0;index<step.actors.size();++index){
        auto& a=step.actors[index];
        // 普通动物仍使用原轻量自身能力，不为其分配人形能力查询及库存状态。
        if(!a.ai_controlled()||a.kind!=NAUTILUS_PLAYER||a.mode==NAUTILUS_REST)continue;
        if(is_innate_action(a.state.body().timeline.id()))continue;
        const auto options=step.effects.ability_options(step.effects.user,a,0);
        const auto valid=[&](ActorId id){return step.effects.can_attack&&step.effects.can_attack(step.effects.user,a.id,id);};
        const double sense=tactics.alert_range_m;
        const auto tracked=step.actors.index_of(a.target_id);
        const bool has_target=tracked&&valid(a.target_id);
        const bool may_disengage=has_target&&minimum_chase_elapsed(step,a,tactics.min_chase_duration_s);
        if(has_target&&!sees(step,a,step.actors[*tracked].pose.p)){
            Vec3 move{};
            if(!search(step,a,tactics.disengage_range_m,may_disengage,move)){
                a.target_id=0;a.pursuit={};a.ai_goal_valid=false;
            }
            const uint32_t cancel=(options.holding||options.awaiting_commit)?actor_cancel_ability_command:0;
            a.ai_hold_goal_s=0;a.ai_threat_tick=0;
            const bool walking=dot(move,move)>.1;
            ActorInputController::submit(a,walking?1:0,0,0,cancel,0);
            ActorInputController::set_motion(a,move,walking?move:a.pose.f,cancel);
            continue;
        }
        if(a.target_id&&(!has_target||(may_disengage&&step.spatial.distance(a.pose.p,step.actors[*tracked].pose.p)>tactics.disengage_range_m+1e-9))){
            a.record_disengage(has_target?"与目标间距超过脱战距离":"目标失效或不可攻击");
            a.target_id=0;a.pursuit={};a.ai_goal_valid=false;
        }
        // 发现距离只用于获取新目标，不能在周期性选敌时清掉已锁定的目标。
        if(!a.target_id&&!options.holding&&!options.awaiting_commit&&(!a.ai_goal_valid||due(step,a,false))){
            step.profiler.decision();a.last_decision_tick=step.tick;a.ai_goal_valid=true;
            const auto selected=acquire_enemy(step,a,sense,enemy_rule_);
            if(a.target_id!=selected){
                a.pursuit={};
                a.ai_notice_tick=step.tick;a.ai_threat_tick=0;a.ai_roam_tick=0;
            }
            a.target_id=selected;
        }
        uint32_t flags=0,action=0;uint64_t command_target=a.target_id;Vec3 move{},face=a.pose.f;
        const auto target_id=(options.holding||options.awaiting_commit)?options.held_target:a.target_id;
        const auto current=step.actors.index_of(target_id);
        if(current&&target_id==a.target_id&&valid(target_id)){
            const auto& enemy=step.actors[*current];const double gap=step.spatial.distance(a.pose.p,enemy.pose.p);
            const bool visible=sees(step,a,enemy.pose.p);
            if(visible&&enemy.id==a.target_id)observe(step,a,enemy);
            if(visible&&gap>.001)face=toward(a.pose.p,enemy.pose.p);
            const auto threat=step.effects.execution?step.effects.execution(step.effects.user,enemy):AbilityExecution{};
            const auto threat_range=step.effects.threat_range?step.effects.threat_range(step.effects.user,enemy):0.;
            const bool hostile_phase=threat.phase==AbilityPhase::prepare||threat.phase==AbilityPhase::windup||threat.phase==AbilityPhase::active;
            const bool danger=visible&&hostile_phase&&threat_range>0&&gap<=threat_range+tactics.threat_margin_m&&
                (!threat.target||threat.target==a.id||threat.kind==AbilityKind::melee||threat.kind==AbilityKind::contact_charge);
            if(!danger)a.ai_threat_tick=0;
            else if(!a.ai_threat_tick)a.ai_threat_tick=step.tick;
            const bool ready=elapsed(a.ai_notice_tick,tactics.reaction_s);
            const bool defending=a.ai_threat_tick&&a.ai_last_defense_tick>=a.ai_threat_tick&&
                options.execution.kind==AbilityKind::guard;
            const bool exposed=threat.kind==AbilityKind::guard||threat.phase==AbilityPhase::recovery||threat.phase==AbilityPhase::interrupted||enemy.status.staggered();
            if((options.holding||options.awaiting_commit)&&(!visible||gap>options.held_range_m+tactics.threat_margin_m)){
                action=actor_cancel_ability_command;a.ai_hold_goal_s=0;
            }else if(ready&&danger&&elapsed(a.ai_threat_tick,tactics.reaction_s)&&
                     (defending||elapsed(a.ai_last_defense_tick,tactics.defense_cooldown_s))){
                // 防御仅在实际威胁、体力足够和公共取消窗口允许时产生意图。
                const GuardOption* guard=nullptr;
                if(options.can_cancel_guard)for(const auto& g:options.guards)
                    if(g.gear&&g.admissible&&(!guard||g.stamina_cost<guard->stamina_cost||
                        (g.stamina_cost==guard->stamina_cost&&g.half_angle_deg>guard->half_angle_deg)))guard=&g;
                if(guard){
                    flags|=guard->flag;
                    if(!defending)a.ai_last_defense_tick=step.tick;
                }
                else if(options.can_evade&&options.can_cancel_evade&&elapsed(a.ai_last_defense_tick,tactics.defense_cooldown_s)){
                    action=NAUTILUS_STEP_EVADE;move=scale(face,-1);a.ai_last_defense_tick=step.tick;
                }
            }
            if(ready&&!flags&&!action){
                if(options.holding){
                    // 释放使用原通道和计划的蓄力时长；不根据角色 ID 随机决定轻重击。
                    if(options.held_s+1e-9>=a.ai_hold_goal_s)action=attack_release_command(options.held_channel);
                }else if(!options.busy&&!options.awaiting_commit){
                    const auto equipped=choose_attack(options,gap,exposed);
                    auto best=equipped;uint64_t change=0;
                    if(options.can_switch&&elapsed(a.ai_last_switch_tick,tactics.switch_cooldown_s)){
                        for(const auto item:a.ai_weapon_items){
                            const auto preview=step.effects.ability_options(step.effects.user,a,item);
                            const auto candidate=choose_attack(preview,gap,exposed);
                            // 收益阈值只和当前装备比较，候选之间取真正最高分。
                            if(candidate&&(!equipped||candidate->score>equipped->score+tactics.switch_margin)&&(!best||candidate->score>best->score+1e-9)){
                                best=candidate;change=item;
                            }
                        }
                    }
                    if(change){
                        action=actor_switch_command;command_target=change;a.ai_last_switch_tick=step.tick;a.ai_retreat_since_tick=0;
                    }else if(equipped){
                        const auto& option=equipped->option;
                        if(gap>option.range_m*tactics.engage_fraction){move=face;a.ai_retreat_since_tick=0;}
                        else{
                            bool retreat=false;
                            if(option.kind==AbilityKind::projectile&&gap<std::min(tactics.projectile_min_range_m,option.range_m*tactics.engage_fraction)){
                                if(!a.ai_retreat_since_tick)a.ai_retreat_since_tick=step.tick;
                                Pose probe{a.pose.p,scale(face,-1)};advance(probe,2./c.radius);
                                // 仅尝试有限时间的局部退让；堵在墙角或持续被追击也能主动射击。
                                retreat=!elapsed(a.ai_retreat_since_tick,tactics.max_retreat_s)&&step.spatial.can_approach(a.pose.p,probe.p);
                            }
                            if(retreat)move=scale(face,-1);
                            else if(visible){
                                a.ai_retreat_since_tick=0;a.ai_hold_goal_s=option.hold_s;action=attack_press_command(option.channel);
                            }
                        }
                    }
                    // 没有可负担的能力时保持空闲恢复体力，而非每步提交必然失败的请求。
                }
            }
        }else{
            a.ai_retreat_since_tick=0;
            if(options.holding||options.awaiting_commit){action=actor_cancel_ability_command;a.ai_hold_goal_s=0;a.ai_goal_valid=false;}
            else if(!options.busy){
                const auto goal=roam_goal(step,a);
                if(step.spatial.distance(a.pose.p,goal)>.6)move=face=toward(a.pose.p,goal);
            }
        }
        ActorInputController::submit(a,dot(move,move)>.1?1:0,0,flags,action,command_target);
        ActorInputController::set_motion(a,move,face,action);
    }
}
void NpcSystem::collect_animal_intent(NpcStep& step,size_t index,double dt,FarUpdateBudget& updates){
    auto& a=step.actors[index];
    if(!a.present()||a.kind==NAUTILUS_PLAYER||a.mode==NAUTILUS_REST)return;
    a.autonomous_motion={};
    if(a.target_id&&!a.pursuit.started)a.pursuit.started=step.tick;
    if(step.status_rules.hit_stun_pauses&&a.status.staggered())return;
    // 自身能力由共享动作与运动阶段推进；AI 不重复推进其时钟或位移。
    if(is_innate_action(a.state.body().timeline.id()))return;
    double idle_dt=dt;
    if(a.simulation_lod==2&&a.mode==NAUTILUS_IDLE){
        const auto& lod=step.significance.config();
        ++a.idle_steps;
        const bool overdue=a.idle_steps>=lod.max_defer_steps;
        if(!overdue&&!step.scheduler.due(step.tick,a.id,lod.far_motion_hz))return;
        if(!updates.admit(overdue)){++far_deferred_;return;}
        ++far_updates_;idle_dt=dt*a.idle_steps;a.idle_steps=0;
    }else a.idle_steps=0;
    if(step.abilities.resolve(a.kind,0,false).innate&&update_beast_pursuit(step,index,dt))return;
    if(a.mode==NAUTILUS_IDLE){
        const auto angle_to=[&](Vec3 p){
            return static_cast<float>(step.spatial.distance(a.pose.p,p)<.001?0:angular(a.pose.f,toward(a.pose.p,p))*180/std::numbers::pi);
        };
        const auto perceive=[&](Vec3 p,double range){
            if(step.spatial.distance(a.pose.p,p)>range)return 0u;
            uint32_t flags=step.spatial.visible(a.pose.p,p)?AI_VISIBLE:0u;
            if((flags&AI_VISIBLE)&&step.spatial.can_approach(a.pose.p,p))flags|=AI_REACHABLE;
            return flags;
        };
        auto goal=roam_goal(step,a);
        if(a.kind==NAUTILUS_RABBIT){
            // 感知与决策可能跨步，缓存只保存实体编号，每次使用前在所属实例重新定位。
            const auto& grid=step.spatial.cells();
            const auto food_slot=a.ai_food?grid.payload(*a.ai_food,Layer::bush):std::nullopt;
            const bool invalid_food=a.ai_food&&(!food_slot||step.bushes[*food_slot].ready>0);
            const auto follow_index=step.actors.index_of(a.ai_follow);
            const bool invalid_follow=a.ai_follow&&(!follow_index||!step.actors[*follow_index].player_controlled());
            const bool fresh=!a.ai_goal_valid||invalid_food||invalid_follow;
            if(fresh||due(step,a,true)){
                step.profiler.perception();a.last_perception_tick=step.tick;
                std::vector<ai::Candidate> candidates;
                const auto ids=step.spatial.bushes_near(a.pose.p,forage_radius(),step.bushes.size());
                candidates.reserve(ids.size());
                for(auto k:ids){
                    const auto& bush=step.bushes[k];
                    if(bush.ready>0||(!a.home_rabbit&&step.spatial.distance(a.nest.p,bush.p)>=12))continue;
                    candidates.push_back({bush.id,static_cast<float>(step.spatial.distance(a.pose.p,bush.p)),angle_to(bush.p),0,0,perceive(bush.p,forage_radius()),0});
                }
                const auto food=select_food(candidates);
                a.ai_food=food.id?std::optional<EntityId>(food.id):std::nullopt;
                a.ai_follow=0;
                double nearest=follow_radius();
                if(a.home_rabbit&&step.friendship)for(auto i:step.spatial.actors_near(a.pose.p,nearest,step.actors.size())){
                    const auto& player=step.actors[i];
                    if(!player.player_controlled())continue;
                    const auto gap=step.spatial.distance(a.pose.p,player.pose.p);
                    if(gap>nearest)continue;
                    const ai::Candidate candidate{player.id,static_cast<float>(gap),angle_to(player.pose.p),0,0,
                        perceive(player.pose.p,follow_radius())|AI_ALIVE,0};
                    const auto follow=select_friend(candidate);
                    if(follow.id){a.ai_follow=follow.id;nearest=gap;}
                }
            }
            if(fresh||due(step,a,false)){
                step.profiler.decision();a.last_decision_tick=step.tick;
                a.ai_action=choose_rabbit_action(a.ai_food.has_value(),a.ai_follow!=0);
                a.ai_goal_valid=true;
            }
            if(a.ai_action==1&&a.ai_food){
                if(auto hit=grid.find(*a.ai_food);hit&&hit->layer==Layer::bush)goal=hit->position;
            }
            else if(a.ai_action==2&&a.ai_follow){if(const auto i=step.actors.index_of(a.ai_follow))goal=step.actors[*i].pose.p;}
        }
        // 夜晚或恶劣天气回巢休息，战斗中的动物不强制打断。
        const bool night=step.environment.state.day_fraction<.22||step.environment.state.day_fraction>.78||step.environment.animals_hide;
        if(night)goal=a.nest.p;
        if(step.spatial.distance(a.pose.p,goal)>1){
            // 生态目标隔墙或贴墙不可达时放弃本次移动，避免左右绕障反复翻转朝向。
            if(!step.spatial.visible(a.pose.p,goal))return;
            const double speed=value(step.characters.get_snapshot(a.id)).effective_attributes.at("movement_speed_mps");
            plan_move(a,toward(a.pose.p,goal),speed,idle_dt,false,step.spatial.distance(a.pose.p,goal));
        }
        return;
    }
    if(a.mode==NAUTILUS_FLEE)plan_move(a,a.pose.f,3.,dt,true);
    if(!a.behavior_remaining())a.set_mode(NAUTILUS_IDLE);
}
}
