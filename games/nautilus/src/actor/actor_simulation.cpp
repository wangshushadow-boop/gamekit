#include "nautilus/actor/actor_simulation.hpp"
#include <iomanip>
#include <locale>
#include <sstream>
#include <unordered_set>
#include <stdexcept>

namespace nautilus {
namespace {
void write_vec(std::ostream& out,Vec3 p){out<<p.x<<' '<<p.y<<' '<<p.z<<' ';}
bool read_vec(std::istream& in,Vec3& p){return bool(in>>p.x>>p.y>>p.z)&&std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
void write_optional(std::ostream& out,const std::optional<Vec3>& p){
    out<<bool(p)<<' ';if(p)write_vec(out,*p);
}
bool read_optional(std::istream& in,std::optional<Vec3>& p){
    bool present=false;if(!(in>>present))return false;
    p.reset();if(!present)return true;Vec3 v;if(!read_vec(in,v))return false;p=v;return true;
}
void write_slot(std::ostream& out,const StateController::SlotSnapshot& slot){
    const auto& t=slot.timeline;
    out<<t.id<<' '<<t.serial<<' '<<t.duration<<' '<<t.elapsed<<' '<<slot.grants<<' '<<bool(slot.buffered)<<' ';
    if(slot.buffered){
        const auto& b=*slot.buffered;const auto& c=b.payload;
        out<<b.priority<<' '<<c.kind<<' '<<c.locked_id<<' '<<c.actor_id<<' '<<c.source_item<<' ';
        write_optional(out,c.dodge_direction);
    }
}
bool read_slot(std::istream& in,StateController::SlotSnapshot& slot,ActorId id){
    auto& t=slot.timeline;bool buffered=false;
    if(!(in>>t.id>>t.serial>>t.duration>>t.elapsed>>slot.grants>>buffered))return false;
    if(!buffered)return true;
    gamekit::action::PriorityBuffer<ActorCommand>::Entry entry{};
    auto& c=entry.payload;
    if(!(in>>entry.priority>>c.kind>>c.locked_id>>c.actor_id>>c.source_item)||c.actor_id!=id||
       (!is_attack_command(c.kind)&&c.kind!=NAUTILUS_DODGE_FORWARD&&c.kind!=NAUTILUS_STEP_EVADE)||
       !read_optional(in,c.dodge_direction))return false;
    slot.buffered=entry;return true;
}
bool nonnegative(double x){return std::isfinite(x)&&x>=0.;}
}

std::string encode_actor_simulation(const ActorRuntime& actor,const ActionActorFacts& facts,
    const std::array<uint64_t,NAUTILUS_SLOT_COUNT>& worn_items,const std::array<uint32_t,NAUTILUS_SLOT_COUNT>& worn_gears,
    std::span<const ActorItemFact> items){
    if(!actor.control||!actor.combat)return {};
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(17);
    const auto& i=*actor.control;const auto& c=*actor.combat;const auto& st=actor.status;
    o<<1<<' '<<actor.id<<' '<<actor.mode<<' '<<actor.stance_<<' '<<actor.pending_item<<' ';
    write_vec(o,actor.pose.p);write_vec(o,actor.pose.f);
    o<<actor.height_<<' '<<actor.vertical_speed_<<' '<<actor.support_offset_m<<' ';
    o<<i.flags_<<' '<<i.walk_<<' '<<i.steer_<<' '<<i.jump_charge_s_<<' '<<i.air_jump_ready_<<' '<<i.air_jump_press_<<' ';
    write_optional(o,i.movement_);write_optional(o,i.walk_forward_);write_vec(o,i.facing_);write_vec(o,i.dodge_direction_);
    o<<i.dodge_distance_m_<<' '<<i.dodge_invulnerable_s_<<' '<<i.dodge_curve_.size()<<' ';
    for(auto v:i.dodge_curve_)o<<v<<' ';
    o<<st.hit_stun<<' '<<st.guard_stun<<' '<<st.hit_stun_cooldown<<' '<<st.push_remaining_m<<' '<<st.push_remaining_s<<' '
     <<st.poise_damage<<' '<<st.invulnerable_s<<' '<<st.super_armor_s<<' ';
    write_vec(o,st.push_direction);
    const auto state=actor.state.snapshot();write_slot(o,state.body);write_slot(o,state.equipment);
    o<<c.melee_step_m_<<' '<<c.attack_input_held_<<' '<<c.attack_release_pending_<<' '
     <<c.attack_hold_s_<<' '<<c.attack_released_hold_s_<<' '<<c.attack_press_target_<<' '
     <<c.attack_windup_<<' '<<c.attack_active_<<' '<<c.attack_recovery_<<' '
     <<c.attack_gear_<<' '<<c.switch_gear_<<' '<<unsigned(c.attack_channel_)<<' '<<unsigned(c.attack_input_channel_)<<' '
     <<c.attack_item_<<' '<<c.attack_input_item_<<' '<<c.attack_heavy_<<' '<<c.attack_counter_<<' '
     <<c.combo_step_<<' '<<c.stamina_regen_delay_<<' '<<c.counter_left_<<' '
     <<std::quoted(c.attack_definition_?c.attack_definition_->id:std::string{})<<' ';
    o<<unsigned(c.sustained.kind)<<' '<<c.sustained.gear<<' '<<c.sustained.item<<' '<<c.sustained.age_s<<' '<<c.sustained.perfect_used<<' ';
    write_vec(o,c.action_direction_);
    // 当前阶段使用的实例序号、装备、资源预算来自同一权威 tick。
    o<<facts.alive<<' '<<facts.stamina<<' '<<facts.max_stamina<<' '<<facts.movement_speed_mps<<' '<<std::quoted(facts.faction)<<' ';
    for(auto id:actor.quickslots)o<<id<<' ';
    for(size_t k=0;k<worn_items.size();++k)o<<worn_items[k]<<' '<<worn_gears[k]<<' ';
    o<<items.size()<<' ';for(const auto& item:items)o<<item.id<<' '<<item.gear<<' '<<item.slot<<' ';
    return o.str();
}

std::optional<ActorSimulationState> decode_actor_simulation(std::string_view text,const ActorSimulationRules& rules){
    if(text.empty()||text.size()>128*1024)return {};
    std::istringstream in{std::string(text)};in.imbue(std::locale::classic());
    ActorSimulationState out;auto& a=out.actor;a.enable_weapon_control();a.player_id=a.session=1;
    auto& i=*a.control;auto& c=*a.combat;auto& st=a.status;
    uint32_t version=0;
    if(!(in>>version>>a.id>>a.mode>>a.stance_>>a.pending_item)||version!=1||!a.id||a.mode>NAUTILUS_RETURN||a.stance_>NAUTILUS_STEP_DODGE)return {};
    if(!read_vec(in,a.pose.p)||!read_vec(in,a.pose.f)||!valid_pose(a.pose)||
       !(in>>a.height_>>a.vertical_speed_>>a.support_offset_m)||!nonnegative(a.height_)||
       !std::isfinite(a.vertical_speed_)||!std::isfinite(a.support_offset_m))return {};
    if(!(in>>i.flags_>>i.walk_>>i.steer_>>i.jump_charge_s_>>i.air_jump_ready_>>i.air_jump_press_)||
       i.flags_>63||i.walk_<-1||i.walk_>1||i.steer_<-1||i.steer_>1||!nonnegative(i.jump_charge_s_)||
       !read_optional(in,i.movement_)||!read_optional(in,i.walk_forward_)||!read_vec(in,i.facing_)||!read_vec(in,i.dodge_direction_))return {};
    size_t count=0;if(!(in>>i.dodge_distance_m_>>i.dodge_invulnerable_s_>>count)||count>NAUTILUS_MOTION_CURVE_MAX||
       !nonnegative(i.dodge_distance_m_)||!nonnegative(i.dodge_invulnerable_s_))return {};
    i.dodge_curve_.resize(count);for(auto& v:i.dodge_curve_)if(!(in>>v)||!nonnegative(v)||v>1)return {};
    if(!(in>>st.hit_stun>>st.guard_stun>>st.hit_stun_cooldown>>st.push_remaining_m>>st.push_remaining_s>>
       st.poise_damage>>st.invulnerable_s>>st.super_armor_s)||!read_vec(in,st.push_direction))return {};
    for(double v:{st.hit_stun,st.guard_stun,st.hit_stun_cooldown,st.push_remaining_m,st.push_remaining_s,st.poise_damage,st.invulnerable_s,st.super_armor_s})
        if(!nonnegative(v))return {};
    StateController::Snapshot state;
    if(!read_slot(in,state.body,a.id)||!read_slot(in,state.equipment,a.id))return {};
    if(state.body.timeline.id!=0&&state.body.timeline.id!=NAUTILUS_PRIMARY_ACTION&&state.body.timeline.id!=NAUTILUS_ATTACK_PRESS&&
       state.body.timeline.id!=NAUTILUS_DODGE_FORWARD&&state.body.timeline.id!=NAUTILUS_STEP_EVADE)return {};
    if(state.equipment.timeline.id&&state.equipment.timeline.id!=NAUTILUS_QUICKSLOT_1)return {};
    a.state.configure(rules.groups);if(!a.state.restore(state))return {};
    unsigned channel=0,input_channel=0,sustained=0;std::string action;
    if(!(in>>c.melee_step_m_>>c.attack_input_held_>>c.attack_release_pending_>>c.attack_hold_s_>>
         c.attack_released_hold_s_>>c.attack_press_target_>>c.attack_windup_>>c.attack_active_>>c.attack_recovery_>>
         c.attack_gear_>>c.switch_gear_>>channel>>input_channel>>c.attack_item_>>c.attack_input_item_>>
         c.attack_heavy_>>c.attack_counter_>>c.combo_step_>>c.stamina_regen_delay_>>c.counter_left_>>std::quoted(action))||
       channel>1||input_channel>1)return {};
    c.attack_channel_=static_cast<InputChannel>(channel);c.attack_input_channel_=static_cast<InputChannel>(input_channel);
    if(!action.empty()){
        const auto& definitions=rules.abilities.definitions();
        const auto it=std::find_if(definitions.begin(),definitions.end(),[&](const auto& d){return d.id==action;});
        if(it==definitions.end())return {};
        c.attack_definition_=&*it;
    }
    if((state.body.timeline.id==NAUTILUS_PRIMARY_ACTION||state.body.timeline.id==NAUTILUS_ATTACK_PRESS)&&!c.attack_definition_)return {};
    for(double v:{c.melee_step_m_,c.attack_hold_s_,c.attack_released_hold_s_,c.attack_windup_,c.attack_active_,c.attack_recovery_,c.stamina_regen_delay_,c.counter_left_})
        if(!nonnegative(v))return {};
    if(!(in>>sustained>>c.sustained.gear>>c.sustained.item>>c.sustained.age_s>>c.sustained.perfect_used)||
       sustained>unsigned(AbilityKind::aim)||!nonnegative(c.sustained.age_s)||!read_vec(in,c.action_direction_))return {};
    c.sustained.kind=static_cast<AbilityKind>(sustained);
    auto& f=out.facts;
    if(!(in>>f.alive>>f.stamina>>f.max_stamina>>f.movement_speed_mps>>std::quoted(f.faction))||
       !nonnegative(f.stamina)||!nonnegative(f.max_stamina)||f.stamina>f.max_stamina+.001||!nonnegative(f.movement_speed_mps))return {};
    for(auto& id:a.quickslots)if(!(in>>id))return {};
    for(size_t k=0;k<out.worn_items.size();++k)if(!(in>>out.worn_items[k]>>out.worn_gears[k]))return {};
    if(!(in>>count)||count>4096)return {};
    std::unordered_set<uint64_t> ids;
    for(size_t k=0;k<count;++k){
        ActorItemFact item;if(!(in>>item.id>>item.gear>>item.slot)||!item.id||!item.gear||item.slot>=NAUTILUS_SLOT_COUNT||!ids.insert(item.id).second)return {};
        out.items.push_back(item);
    }
    if(!(in>>std::ws).eof())return {};
    return std::optional<ActorSimulationState>{std::move(out)};
}

nautilus_motion_state capture_motion_state(const ActorRuntime& actor)noexcept{
    const auto& input=*actor.control;
    nautilus_motion_state out{actor.pose.p,actor.pose.f,actor.height_,actor.vertical_speed_,actor.support_offset_m,
        uint32_t(input.air_jump_ready_),uint32_t(input.air_jump_press_),input.jump_charge_s_};
    const auto& t=actor.state.body().timeline;
    if((t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE)&&!t.complete()){
        out.dodge_command=t.id();out.dodge_elapsed_s=t.elapsed();out.dodge_duration_s=t.duration();
        out.dodge_distance_m=input.dodge_distance_m_;out.dodge_direction=input.dodge_direction_;out.dodge_serial=t.serial();
    }
    return out;
}

nautilus_actor_combat_frame sample_actor_combat(const ActorRuntime& a,const ActionSystem& actions,
    const WeaponSystem& weapons,const CombatGeometry& geometry,Vec3 foot) noexcept {
    nautilus_actor_combat_frame row{};const auto state=actions.attack_state(a);
    row.id=a.id;row.height_m=a.height_;row.stance=a.stance_;row.stage=state.stage;row.flags=(a.control->flags_&~uint32_t(NAUTILUS_INPUT_BOW_AIM))|(actions.aim_active(a)?uint32_t(NAUTILUS_INPUT_BOW_AIM):0u);
    row.dodge_phase=actions.dodge_elapsed(a)<0?-1.:std::clamp(actions.dodge_elapsed(a)/actions.dodge_duration(a),0.,1.);
    row.switch_phase=actions.switch_phase(a);
    row.elapsed_s=state.elapsed_s;row.duration_s=state.duration_s;row.windup_s=state.windup_s;row.active_s=state.active_s;
    row.charge=state.attack_charge_phase;row.prepare=state.attack_prepare_fraction;row.jump=state.jump_charge_phase;
    row.evade_direction=state.evade_direction;row.gear=state.gear;row.moving=a.control->walk_!=0||state.stage==NAUTILUS_ATTACK_APPROACH;
    for(uint32_t i=0;i<NAUTILUS_SLOT_COUNT;++i)row.gears[i]=actions.worn(a,i);
    std::copy(std::begin(state.animation),std::end(state.animation),row.animation);
    if(state.stage||actions.aim_active(a))row.action_direction=a.combat->action_direction_;
    row.serial=state.serial;row.world_origin=foot;
    const bool projectile=actions.has_projectile(state.gear);
    row.pose_phase=attack_pose_phase(state,projectile,geometry.contact_phase(state.animation));row.guard_phase=0;
    const auto primary=actions.binding(a,InputChannel::primary),secondary=actions.binding(a,InputChannel::secondary);
    row.primary_gear=primary.gear;row.primary_binding=static_cast<uint32_t>(primary.kind);
    row.secondary_gear=secondary.gear;row.secondary_binding=static_cast<uint32_t>(secondary.kind);
    row.guard_gear=actions.guard_gear(a);
    if(const auto gear=row.guard_gear){
        const auto& capability=*weapons.profile(gear).guard;
        if(const auto* profile=geometry.shield(capability.geometry))row.guard_phase=profile->phase;
        std::copy(capability.animation.begin(),capability.animation.end(),row.guard_animation);
    }
    for(const auto b:{primary,secondary})if(b.kind==BindingKind::aim){
        const auto& p=*weapons.profile(b.gear).attack->projectile;
        std::copy(p.aim_animation.begin(),p.aim_animation.end(),row.aim_animation);break;
    }
    if(row.switch_phase>=0){
        const auto& animation=weapons.profile(a.combat->switch_gear_).switch_animation;
        std::copy(animation.begin(),animation.end(),row.switch_animation);
    }
    return row;
}

namespace {
struct ForcedMotionSlice {double distance=0,seconds=0;};
ForcedMotionSlice consume_forced_motion(StatusState& status,double dt) noexcept {
    if(status.push_remaining_s<=1e-9||status.push_remaining_m<=1e-9)return {};
    const double slice=std::min(dt,status.push_remaining_s);
    const double distance=status.push_remaining_m*slice/status.push_remaining_s;
    status.push_remaining_m=std::max(0.,status.push_remaining_m-distance);
    status.push_remaining_s=std::max(0.,status.push_remaining_s-slice);
    return {distance,slice};
}
}
bool ActorSimulation::eligible(const ActorRuntime& actor) noexcept {
    return actor.id&&actor.present()&&actor.control&&actor.combat&&actor.mode!=NAUTILUS_REST;
}

double ActorSimulation::advance_motion(ActorRuntime& actor,ActionSystem& actions,const ActorMotionPort& port){
    if(!eligible(actor))return 0.;
    constexpr double dt=motion_step_s;
    if(!port.facts)throw std::logic_error("missing actor motion facts");
    const auto facts=port.facts(port.user,actor,dt);
    const auto intent=actions.prepare_motion(actor,dt,facts.walk_speed,facts.surface,
        actions.has_projectile(actions.movement_attack_gear(actor)));
    auto& input=*actor.control;
    const auto push=consume_forced_motion(actor.status,dt);
    const auto before=actor.pose;
    if(facts.physical){
        if(!port.ground_speed||!port.physical_step)throw std::logic_error("missing actor physics port");
        const auto ground_speed=[&](Pose direction,double speed){return port.ground_speed(port.user,direction,speed);};
        Vec3 delta{};
        if(push.seconds>0){
            const auto dir=toward(actor.pose.p,actor.status.push_direction);
            delta=scale(dir,ground_speed({actor.pose.p,dir},push.distance/push.seconds)*push.seconds);
            actor.status.push_direction=dir;
        }
        auto dodge=actions.begin_dodge_step(actor,dt);
        step_physical_motion(actor,input.walk_forward_,intent,dodge,dt,delta,ground_speed,
            [&](Vec3 movement,double seconds){port.physical_step(port.user,actor,movement,seconds);});
        if(push.seconds>0)actor.status.push_direction=transport_tangent(before.p,actor.pose.p,actor.status.push_direction);
        if(dodge.command)input.dodge_direction_=dodge.direction;
    }else{
        if(!port.reference_move)throw std::logic_error("missing reference motion port");
        const auto move=[&](Vec3 dir,double distance,double seconds,bool slide){
            port.reference_move(port.user,actor,dir,distance,seconds,slide);
        };
        if(push.seconds>0){
            move(toward(actor.pose.p,actor.status.push_direction),push.distance,push.seconds,false);
            actor.status.push_direction=actor.pose.f;actor.pose.f=transport_tangent(before.p,actor.pose.p,before.f);
        }
        auto dodge=actions.begin_dodge_step(actor,dt);
        drive_motion(actor.pose,input.walk_forward_,intent,dodge,dt,
            [&](Vec3 direction,double distance,bool slide){move(direction,distance,dt,slide);});
        if(dodge.command)input.dodge_direction_=dodge.direction;
    }
    return intent.speed*intent.water;
}
void ActorSimulation::advance_weapon(ActorRuntime& actor,ActionSystem& actions,const ActorAbilityPort& port,double speed){
    if(!eligible(actor))return;
    constexpr double dt=motion_step_s;
    const auto active=actions.execution(actor);
    if(active.kind==AbilityKind::none||active.phase==AbilityPhase::approach)actor.combat->action_direction_={};
    const bool approaching=port.prepare&&port.prepare(port.user,actor,active,dt,speed);
    if(!active.is_weapon()||actor.status.staggered())return;
    // 动作时钟只在共享阶段推进；机制层只消费只读时间区间。
    const auto tick=actions.advance_weapon(actor,dt,approaching);
    if(port.commit)port.commit(port.user,actor,tick,approaching);
}
void ActorSimulation::step(std::span<ActorRuntime> actors,ActionSystem& actions,const ActorSimulationPorts& ports,Profiler* profiler){
    constexpr double dt=motion_step_s;
    speeds_.resize(actors.size());
    std::fill(speeds_.begin(),speeds_.end(),0.);
    const auto measure=[&](Profiler::Phase phase,auto&& run){
        if(profiler){Profiler::Scope timer(*profiler,phase);run();}
        else run();
    };
    const auto visit=[&](bool ordered,auto&& run){
        for(size_t slot=0;slot<actors.size();++slot){
            const size_t index=ordered&&ports.ordered_slot?ports.ordered_slot(ports.user,slot):slot;
            if(index>=actors.size())throw std::logic_error("actor step order");
            if(eligible(actors[index]))run(actors[index],index);
        }
    };
    // 全局阶段屏障：所有角色处理输入和换装后才刷新碰撞，所有角色移动后才结算攻击。
    measure(Profiler::action,[&]{
        visit(true,[&](ActorRuntime& actor,size_t){
            actions.tick_actor_status(actor,dt);
            actions.process_action_requests(actor,dt);
            actions.update_switch(actor,dt);
        });
    });
    if(ports.refresh_collision)measure(Profiler::spatial,[&]{ports.refresh_collision(ports.user);});
    measure(Profiler::movement,[&]{
        visit(false,[&](ActorRuntime& actor,size_t index){speeds_[index]=advance_motion(actor,actions,ports.motion);});
    });
    measure(Profiler::combat,[&]{
        visit(true,[&](ActorRuntime& actor,size_t index){advance_weapon(actor,actions,ports.ability,speeds_[index]);});
        if(ports.after_abilities)ports.after_abilities(ports.user,dt);
    });
    if(ports.before_finish)ports.before_finish(ports.user,dt);
    measure(Profiler::action,[&]{visit(false,[&](ActorRuntime& actor,size_t){actions.finish_ability(actor);});});
}
}
