#include "nautilus/systems/action/locomotion_actions.hpp"
#include "nautilus/systems/combat_relations.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
bool LocomotionActions::can_air_jump(const ActorRuntime& actor) const {
    return actor.control->air_jump_ready_&&ctx_.action_policies_.air_jump.permits(queries_.actor_tags(actor));
}

Admission LocomotionActions::jump_admission(const ActorRuntime& actor,gamekit::action::Tags tags) const {
    if(actor.control->air_jump_press_||queries_.buffered_dodge(actor))return Admission::reject;
    return actor.state.arbitrate(ctx_.action_policies_.jump,tags,queries_.attack_remaining(actor)>0,queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP),false);
}

void LocomotionActions::press_jump(ActorRuntime& actor) {
    (*actor.control).air_jump_press_=actor.height_>0||actor.vertical_speed_!=0;
    if(!actor.control->air_jump_press_||!can_air_jump(actor))return;
    actor.vertical_speed_=ctx_.config_.jump_speed;
    (*actor.control).air_jump_ready_=false;
}

void LocomotionActions::jump(ActorRuntime& actor) {
    // 起跳命令代表释放空格，先取出并清空蓄力，失败时也不保留旧输入。
    const double charge=std::clamp((*actor.control).jump_charge_s_/ctx_.config_.jump_hold_max_s,0.,1.);
    (*actor.control).jump_charge_s_=0;
    // 空中按下已经处理，即使一直按到落地，松键也不再触发地面跳。
    if((*actor.control).air_jump_press_){(*actor.control).air_jump_press_=false;return;}
    const auto admission=jump_admission(actor,queries_.actor_tags(actor));
    if(admission==Admission::reject)return;
    if(admission==Admission::interrupt)abilities_.cancel_attack(actor);
    // 蓄力只改变起跳初速度；竖直积分继续由现有运动执行器负责。
    actor.vertical_speed_=std::lerp(ctx_.config_.jump_min_speed,ctx_.config_.jump_speed,charge);
    (*actor.control).air_jump_ready_=true;
}

Admission LocomotionActions::dodge_admission(const ActorRuntime& actor,uint32_t kind) const {
    if(queries_.switching(actor)||queries_.guard_requested(actor)||(actor.control->flags_&NAUTILUS_INPUT_CROUCH))return Admission::reject;
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    const auto admission=actor.state.arbitrate(ctx_.action_policies_.evade,queries_.actor_tags(actor),actor.state.body().timeline.active(),queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_DODGE),true);
    if(admission==Admission::start||admission==Admission::interrupt){
        const double cost=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_stamina:ctx_.config_.dodge_stamina;
        if(!ctx_.has_stamina(actor,cost))return Admission::reject;
    }
    return admission;
}

bool LocomotionActions::dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction) {
    const auto admission=dodge_admission(actor,kind);
    if(admission==Admission::reject)return false;
    if(admission==Admission::buffer){
        actor.state.body().buffer.offer(ActorCommand{kind,0,direction,actor.id},ctx_.action_policies_.evade.priority);
        return true;
    }
    const double cost=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_stamina:ctx_.config_.dodge_stamina;
    if(!ctx_.spend_stamina(actor,cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    abilities_.cancel_attack(actor);actor.state.body().buffer.clear();
    auto& player=actor;
    Vec3 desired=direction?(dot(*direction,*direction)>0?*direction:scale(player.pose.f,-1)):player.pose.f;
    (*actor.control).dodge_direction_=toward(player.pose.p,desired);
    // 位移方向与业务朝向完全分离；翻滚的临时转身仅由表现层处理。
    const double duration=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_duration_s:ctx_.config_.dodge_duration_s;
    // 本次动作固定使用起手时的参数，热调从下一次起手生效。
    actor.control->dodge_distance_m_=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_distance_m:ctx_.config_.dodge_distance_m;
    actor.control->dodge_invulnerable_s_=kind==NAUTILUS_STEP_EVADE?ctx_.config_.step_dodge_invulnerable_s:ctx_.config_.dodge_invulnerable_s;
    if(kind!=NAUTILUS_STEP_EVADE)actor.control->dodge_curve_=ctx_.config_.dodge_curve;
    require(actor.start_action({kind,0,direction,actor.id},duration,ctx_.action_policies_.evade,queries_.actor_tags(actor)),"start evade timeline");
    return true;
}

bool LocomotionActions::can_charge_jump(const ActorRuntime& actor) const {
    return !actor.control->air_jump_press_&&actor.height_<=0&&actor.vertical_speed_==0&&queries_.dodge_elapsed(actor)<0&&actor.status.guard_stun<=0&&
        !queries_.buffered_dodge(actor)&&!queries_.guard_requested(actor)&&!(actor.control->flags_&NAUTILUS_INPUT_CROUCH)&&queries_.can_cancel_attack(actor,NAUTILUS_CANCEL_JUMP);
}

void LocomotionActions::tick_jump_charge(ActorRuntime& actor,double dt) {
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    if((actor.control->flags_&NAUTILUS_INPUT_JUMP_HELD)&&can_charge_jump(actor))
        (*actor.control).jump_charge_s_=std::min(ctx_.config_.jump_hold_max_s,(*actor.control).jump_charge_s_+dt);
    else (*actor.control).jump_charge_s_=0;
}
}
