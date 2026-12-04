#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace nautilus {
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}

// 游戏动作编排：Action 模块拥有时钟与缓冲，业务负责定义、资源和具体副作用。
const AttackDefinition* Game::find_attack(std::string_view id) const noexcept{
    const auto it=std::find_if(attack_definitions_.begin(),attack_definitions_.end(),[&](const auto& a){return a.id==id;});
    return it==attack_definitions_.end()?nullptr:&*it;
}
const AttackDefinition* Game::entry_attack(uint32_t gear,bool heavy) const noexcept{
    const auto it=std::find_if(attack_definitions_.begin(),attack_definitions_.end(),[&](const auto& a){return a.entry&&a.gear==gear&&a.heavy==heavy;});
    return it==attack_definitions_.end()?nullptr:&*it;
}
bool Game::spend_stamina(double amount){
    const auto player=value(characters_.get_snapshot(actors_[0].id));
    if(player.stamina+1e-6<amount)return false;
    if(amount>0){
        value(characters_.apply_stamina_delta(player.id,-static_cast<float>(amount)));
        stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
gamekit::action::Tags Game::action_tags() const noexcept{
    namespace tag=nautilus::action_tags;
    // 玩家死亡在同一固定步内重生；当前有效会话始终拥有存活玩家。
    gamekit::action::Tags tags=tag::alive;
    tags|=(height_>0||vertical_speed_!=0)?tag::airborne:tag::grounded;
    if(guard_stun_>0)tags|=tag::staggered;
    if(flags_&NAUTILUS_INPUT_SECONDARY)tags|=tag::guard_input;
    if(flags_&NAUTILUS_INPUT_CROUCH)tags|=tag::crouch_input;
    if(flags_&NAUTILUS_INPUT_JUMP_HELD)tags|=tag::jump_held;
    if(attack_remaining()>0)tags|=tag::attacking;
    if(dodge_elapsed()>=0)tags|=tag::evading;
    if(walk_||steer_)tags|=tag::moving;
    if(stance_==NAUTILUS_SPRINT)tags|=tag::sprinting;
    if(stance_==NAUTILUS_GUARD)tags|=tag::guard_pose;
    if(stance_==NAUTILUS_CROUCH)tags|=tag::crouch_pose;
    return tags;
}
double Game::attack_remaining() const noexcept{
    const auto& t=body_actions_.timeline;
    if(preparing_attack())return std::max(.02,t.remaining()); // 满蓄力仍占用全身动作组，直到释放
    return t.id()==NAUTILUS_PRIMARY_ACTION?t.remaining():0.;
}
double Game::dodge_elapsed() const noexcept{
    const auto& t=body_actions_.timeline;
    return t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE?t.elapsed():-1.;
}
bool Game::buffered_attack() const noexcept{
    const auto* entry=body_actions_.buffer.peek();
    return entry&&(entry->payload.kind==NAUTILUS_PRIMARY_ACTION||entry->payload.kind==NAUTILUS_HEAVY_ATTACK);
}
bool Game::buffered_dodge() const noexcept{
    const auto* entry=body_actions_.buffer.peek();
    return entry&&(entry->payload.kind==NAUTILUS_DODGE_FORWARD||entry->payload.kind==NAUTILUS_STEP_EVADE);
}
void Game::clear_attack_buffer() noexcept{
    if(buffered_attack())body_actions_.buffer.clear();
}
uint32_t Game::attack_cancel_mask() const noexcept{
    if(preparing_attack())return NAUTILUS_CANCEL_DODGE|NAUTILUS_CANCEL_GUARD;
    if(!attack_definition_||attack_remaining()<=0)return 0;
    const auto& t=body_actions_.timeline;
    const auto mask=attack_definition_->cancel_actions;
    // 具体窗口由动作配置换算，通用模块统一判定左闭右开边界。
    const std::array<gamekit::action::CancelWindow,3> windows{{
        {attack_definition_->cancel_windup?mask&uint32_t(NAUTILUS_CANCEL_GUARD):0u,0.,attack_windup_},
        {mask&~uint32_t(NAUTILUS_CANCEL_DODGE),t.duration()-attack_definition_->cancel_recovery_s,t.duration()},
        {mask&uint32_t(NAUTILUS_CANCEL_DODGE),0.,t.duration()*config_.attack_dodge_cancel_phase}
    }};
    auto allowed=gamekit::action::cancel_mask(t.elapsed(),windows);
    if(melee_step_m_>0)allowed|=mask&NAUTILUS_CANCEL_DODGE;
    return allowed;
}
bool Game::can_cancel_attack(uint32_t action) const noexcept{
    if(attack_remaining()<=0)return true;
    // 业务判断与快照共用取消窗口，不在每步复制动作字符串。
    return (attack_cancel_mask()&action)!=0;
}
void Game::begin_combat_debug() noexcept{
    const auto serial=attack_debug_.serial+1;
    attack_debug_={};attack_debug_.serial=serial;attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
    attack_debug_.attack_range_m=attack_range();
}
void Game::cancel_attack() noexcept{
    bow_sight_.reset();
    if(attack_debug_.status==NAUTILUS_DEBUG_RUNNING){
        attack_debug_.status=NAUTILUS_DEBUG_CANCELLED;
        if(melee_target_)attack_debug_.target_distance_m=distance(actors_[0].pose.p,actors_[*melee_target_].pose.p);
        last_attack_debug_=attack_debug_;
    }
    if(body_actions_.timeline.id()==NAUTILUS_PRIMARY_ACTION||preparing_attack())body_actions_.timeline.cancel();
    clear_attack_input();
    melee_step_m_=0;melee_target_.reset();gather_target_.reset();attack_hits_.clear();
    attack_definition_=nullptr;clear_attack_buffer();combo_step_=0;
    attack_resolved_=attack_heavy_=attack_counter_=attack_landed_=false;
}
bool Game::start_attack(const AttackDefinition& definition,uint64_t locked_id,uint32_t combo_step,bool prepared,double prefix){
    const double duration=definition.windup_s+definition.active_s+definition.recovery_s;
    const auto tags=action_tags();
    if(definition.gear!=inventory_system_.worn(0)||!body_actions_.timeline.can_start(NAUTILUS_PRIMARY_ACTION,duration,action_policies_.attack,tags))return false;
    if(!spend_stamina(definition.stamina_cost))return false;
    require(body_actions_.timeline.start(NAUTILUS_PRIMARY_ACTION,duration,action_policies_.attack,tags),"start attack timeline");
    if(!prepared){melee_step_m_=0;melee_target_.reset();gather_target_.reset();}
    attack_definition_=&definition;combo_step_=combo_step;
    attack_gear_=definition.gear;attack_resolved_=false;attack_heavy_=definition.heavy;attack_landed_=false;attack_hits_.clear();
    attack_windup_=definition.windup_s;attack_active_=definition.active_s;attack_recovery_=definition.active_s+definition.recovery_s;
    attack_damage_scale_=definition.damage_scale;attack_impact_scale_=definition.impact_scale;
    attack_counter_=counter_left_>0&&attack_gear_!=NAUTILUS_GEAR_BOW+1;
    if(attack_counter_){attack_damage_scale_*=config_.counter_damage_scale;counter_left_=0;}
    if(!prepared)begin_combat_debug();
    if(!prepared&&attack_gear_!=NAUTILUS_GEAR_BOW+1)select_melee_target(locked_id);
    if(prepared){
        // 从已展示的准备进度继续，绝不从动画起点重新播放前摇。
        body_actions_.timeline.advance(definition.windup_s*std::clamp(prefix,0.,.85));
        if(definition.heavy)attack_damage_scale_*=std::lerp(1.,std::max(1.,config_.attack_charge_damage_max/definition.damage_scale),
            std::clamp((preparation_hold()-config_.attack_hold_threshold_s)/(config_.attack_charge_max_s-config_.attack_hold_threshold_s),0.,1.));
    }
    if(attack_gear_==NAUTILUS_GEAR_BOW+1&&prepared){
        loose_arrow(std::clamp(preparation_hold()/config_.bow_draw_s,0.,1.));
        body_actions_.timeline.advance(std::max(0.,attack_windup_-body_actions_.timeline.elapsed()));
    }
    say(NAUTILUS_SWING);
    return true;
}
void Game::consume_buffered_attack(){
    if(!buffered_attack()||body_actions_.timeline.active())return;
    const auto next=*body_actions_.buffer.take();
    const bool heavy=next.kind==NAUTILUS_HEAVY_ATTACK;
    const auto* definition=!heavy&&attack_definition_&&!attack_definition_->next_action.empty()
        ?find_attack(attack_definition_->next_action):nullptr;
    const uint32_t next_step=definition?combo_step_+1:1;
    if(!definition)definition=entry_attack(inventory_system_.worn(0),heavy);
    if(definition)start_attack(*definition,next.locked_id,next_step);
}
bool Game::preparing_attack() const noexcept{return body_actions_.timeline.id()==NAUTILUS_ATTACK_PRESS;}
void Game::clear_attack_input() noexcept{
    attack_input_held_=attack_release_pending_=false;attack_hold_s_=attack_released_hold_s_=attack_approach_s_=0;attack_press_target_=0;
}
bool Game::begin_attack_prepare(uint64_t locked_id,bool chain){
    const auto* definition=entry_attack(inventory_system_.worn(0),false);
    uint32_t combo=1;
    if(chain&&attack_definition_&&attack_definition_->gear==inventory_system_.worn(0)&&!attack_definition_->next_action.empty()){
        if(const auto* next=find_attack(attack_definition_->next_action)){definition=next;combo=combo_step_+1;}
    }
    if(!definition||buffered_dodge()||!body_actions_.timeline.can_start(NAUTILUS_ATTACK_PRESS,config_.attack_charge_max_s,action_policies_.attack,action_tags()))return false;
    if(!body_actions_.timeline.start(NAUTILUS_ATTACK_PRESS,config_.attack_charge_max_s,action_policies_.attack,action_tags()))return false;
    melee_step_m_=0;melee_target_.reset();gather_target_.reset();attack_hits_.clear();
    attack_definition_=definition;attack_gear_=definition->gear;combo_step_=combo;
    attack_heavy_=attack_counter_=attack_resolved_=attack_landed_=false;
    attack_approach_s_=0;begin_combat_debug();
    if(attack_gear_!=NAUTILUS_GEAR_BOW+1)select_melee_target(locked_id);
    return true;
}
void Game::attack_press(uint64_t locked_id){
    if(inventory_system_.worn(0)==NAUTILUS_GEAR_BOW+1&&body_actions_.timeline.active())return;
    if(switching()||attack_input_held_||buffered_dodge()||
       !entry_attack(inventory_system_.worn(0),false)||!action_policies_.attack.permits(action_tags()))return;
    attack_input_held_=true;attack_hold_s_=0;attack_press_target_=locked_id;
    // 已提交的挥击不能被下一次按下打断；释放时进入原有单槽连击缓冲。
    if(!body_actions_.timeline.active()&&!begin_attack_prepare(locked_id))clear_attack_input();
}
void Game::attack_release(){
    if(!attack_input_held_)return; // 被闪避、格挡或暂停取消后的释放无效
    attack_input_held_=false;
    if(preparing_attack()&&!attack_release_pending_){attack_released_hold_s_=attack_hold_s_;attack_release_pending_=true;return;}
    const bool heavy=attack_hold_s_+1e-9>=config_.attack_hold_threshold_s&&entry_attack(inventory_system_.worn(0),true)!=nullptr;
    const auto target=attack_press_target_;
    // 前一个短按已释放但还在接敌/准备时，也允许保存一次后继攻击。
    attack_hold_s_=0;attack_press_target_=0;
    primary_action(target,heavy);
}
double Game::preparation_fraction() const noexcept{
    if(!preparing_attack())return 0;
    if(attack_gear_==NAUTILUS_GEAR_BOW+1)return std::clamp(preparation_hold()/config_.bow_draw_s,0.,1.);
    const double settle=std::clamp(body_actions_.timeline.elapsed()/config_.attack_prepare_min_s,0.,1.);
    const double charge=std::clamp(preparation_hold()/config_.attack_charge_max_s,0.,1.);
    // 至少完成一次短准备；蓄力姿态始终停在有效命中之前。
    return .85*settle*std::max(.55,charge);
}
void Game::update_attack_prepare(double dt,bool approaching){
    if(!preparing_attack())return;
    if(approaching)return; // 走到目标前才开始准备姿态
    body_actions_.timeline.advance(dt);
    if(melee_target_){
        auto& player=actors_[0];const auto& target=actors_[*melee_target_];
        if(target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)>.001&&
           distance(player.pose.p,target.pose.p)<=config_.melee_assist_range_m&&visible(player.pose.p,target.pose.p)){
            const auto desired=toward(player.pose.p,target.pose.p);
            Pose right=player.pose;turn(right,std::numbers::pi/2);
            const auto angle=std::atan2(dot(right.f,desired),dot(player.pose.f,desired));
            turn(player.pose,std::clamp(angle,-config_.turn_speed*dt*3.,config_.turn_speed*dt*3.));
        }
        swing_from_=swing_toward_=player.pose.f;
    }
    if(!attack_release_pending_||(attack_gear_!=NAUTILUS_GEAR_BOW+1&&body_actions_.timeline.elapsed()+1e-9<config_.attack_prepare_min_s))return;
    const auto* definition=attack_definition_;
    uint32_t combo=combo_step_;
    if(preparation_hold()+1e-9>=config_.attack_hold_threshold_s)
        if(const auto* heavy=entry_attack(inventory_system_.worn(0),true)){definition=heavy;combo=1;}
    const double prefix=preparation_fraction();
    body_actions_.timeline.cancel();
    const bool started=definition&&start_attack(*definition,attack_press_target_,combo,true,prefix);
    if(!started)cancel_attack();
    else{
        // 已缓存的下一击及尚未松开的下一次按键保留，当前释放数据清空。
        attack_release_pending_=false;attack_released_hold_s_=attack_approach_s_=0;
        if(!attack_input_held_){attack_hold_s_=0;attack_press_target_=0;}
    }
}
void Game::primary_action(uint64_t locked_id,bool heavy){
    const auto* definition=entry_attack(inventory_system_.worn(0),heavy);
    if(!definition||buffered_dodge()||!action_policies_.attack.permits(action_tags()))return;
    if(preparing_attack()){
        if(attack_release_pending_)body_actions_.buffer.offer(Action{static_cast<uint32_t>(heavy?NAUTILUS_HEAVY_ATTACK:NAUTILUS_PRIMARY_ACTION),locked_id,{}},action_policies_.attack.priority);
        return;
    }
    if(attack_remaining()>0){
        // buffer_s 表示允许缓存时的最大剩余攻击时间，默认覆盖完整攻击周期。
        // 接敌冻结 swing，已缓存输入随当前动作保留；多次点击不无限排队或重复消耗体力。
        if(attack_definition_&&attack_definition_->buffer_s>0&&
           attack_remaining()<=attack_definition_->buffer_s+1e-9)
            body_actions_.buffer.offer(Action{static_cast<uint32_t>(heavy?NAUTILUS_HEAVY_ATTACK:NAUTILUS_PRIMARY_ACTION),locked_id,{}},action_policies_.attack.priority);
        return;
    }
    start_attack(*definition,locked_id,1);
}
uint32_t Game::player_action_mode() const noexcept{
    if(guard_stun_>0)return NAUTILUS_PLAYER_STAGGER;
    if(dodge_elapsed()>=0)return NAUTILUS_PLAYER_DODGE;
    if(attack_remaining()>0)return NAUTILUS_PLAYER_ATTACK;
    if(height_>0||vertical_speed_>0)return NAUTILUS_PLAYER_AIRBORNE;
    if(stance_==NAUTILUS_GUARD)return NAUTILUS_PLAYER_GUARD;
    return walk_||steer_?NAUTILUS_PLAYER_MOVE:NAUTILUS_PLAYER_IDLE;
}
void Game::press_jump(){
    air_jump_press_=height_>0||vertical_speed_!=0;
    if(!air_jump_press_||!air_jump_ready_||guard_stun_>0||dodge_elapsed()>=0||attack_remaining()>0||
       (flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH)))return;
    vertical_speed_=config_.jump_speed;
    air_jump_ready_=false;
}
void Game::jump(){
    // 起跳命令代表释放空格，先取出并清空蓄力，失败时也不保留旧输入。
    const double charge=std::clamp(jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    jump_charge_s_=0;
    // 空中按下已经处理，即使一直按到落地，松键也不再触发地面跳。
    if(air_jump_press_){air_jump_press_=false;return;}
    if(!action_policies_.jump.permits(action_tags()))return;
    if(buffered_dodge()||!can_cancel_attack(NAUTILUS_CANCEL_JUMP))return;
    if(attack_remaining()>0)cancel_attack();
    // 蓄力只改变起跳初速度；竖直积分继续由现有运动执行器负责。
    vertical_speed_=std::lerp(config_.jump_min_speed,config_.jump_speed,charge);
    air_jump_ready_=true;
}
double Game::dodge_duration() const noexcept{
    return body_actions_.timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
}
double Game::dodge_invulnerability() const noexcept{
    return body_actions_.timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s;
}
bool Game::dodge(uint32_t kind,std::optional<Vec3> direction){
    if(switching()||(flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH)))return false;
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    if(!action_policies_.evade.permits(action_tags())||!can_cancel_attack(NAUTILUS_CANCEL_DODGE)){
        body_actions_.buffer.offer(Action{kind,0,direction},action_policies_.evade.priority);
        return true;
    }
    const double cost=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_stamina:config_.dodge_stamina;
    if(!spend_stamina(cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    cancel_attack();body_actions_.buffer.clear();
    auto& player=actors_[0];
    Vec3 desired=direction?(dot(*direction,*direction)>0?*direction:scale(player.pose.f,-1)):player.pose.f;
    dodge_direction_=toward(player.pose.p,desired);
    // 位移方向与业务朝向完全分离；翻滚的临时转身仅由表现层处理。
    const double duration=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
    require(body_actions_.timeline.start(kind,duration,action_policies_.evade,action_tags()),"start evade timeline");
    return true;
}
double Game::dodge_progress(double elapsed) const noexcept{
    const double t=std::clamp(elapsed/dodge_duration(),0.,1.);
    // 闪身使用平滑加减速；翻滚按真实动作的累计根位移比例推进。
    if(body_actions_.timeline.id()==NAUTILUS_STEP_EVADE)return t*t*(3-2*t);
    const auto& curve=config_.dodge_curve;
    const double x=t*(curve.size()-1);
    const size_t i=static_cast<size_t>(x);
    if(i+1>=curve.size())return curve.back();
    return std::lerp(curve[i],curve[i+1],x-i);
}
void Game::process_action_requests(double dt){
    if(dodge_elapsed()>=0&&body_actions_.timeline.complete())body_actions_.timeline.finish();
    // 一次动作只保存一个后续闪避；已缓存时，本固定步新增的重复闪避全部丢弃。
    const auto is_evade=[](const Action& a){return a.kind==NAUTILUS_DODGE_FORWARD||a.kind==NAUTILUS_STEP_EVADE;};
    const auto evade=std::find_if(actions_.begin(),actions_.end(),is_evade);
    std::optional<Action> incoming;
    if(evade!=actions_.end())incoming=*evade;
    std::erase_if(actions_,is_evade);
    const bool guarding=(flags_&NAUTILUS_INPUT_SECONDARY)!=0;
    if((flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))&&buffered_dodge())body_actions_.buffer.clear();
    if(buffered_dodge()){
        if(!body_actions_.timeline.active()&&action_policies_.evade.permits(action_tags())){
            const auto next=*body_actions_.buffer.take();dodge(next.kind,next.dodge_direction);
        }
    }else if(incoming)dodge(incoming->kind,incoming->dodge_direction);
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&attack_remaining()>0&&!buffered_dodge()&&can_cancel_attack(NAUTILUS_CANCEL_GUARD)&&!height_&&dodge_elapsed()<0)cancel_attack();
    if(buffered_attack()){
        if(guarding)clear_attack_buffer();
        else if(attack_remaining()<=0)consume_buffered_attack();
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if(actions_.empty()&&attack_remaining()<=0&&!buffered_attack()&&!guarding&&dodge_elapsed()<0&&
        !(walk_&&(flags_&NAUTILUS_INPUT_SPRINT))&&stamina_regen_delay_<=0){
        const auto player=value(characters_.get_snapshot(actors_[0].id));
        if(player.stamina<player.effective_attributes.max_stamina)
            value(characters_.apply_stamina_delta(player.id,static_cast<float>(config_.stamina_regen_mps*dt)));
    }
    while(!actions_.empty()){
        const auto action=actions_.front();actions_.pop_front();
        if(action.kind>=NAUTILUS_QUICKSLOT_1&&action.kind<=NAUTILUS_QUICKSLOT_4){
            select_quickslot(action.kind-NAUTILUS_QUICKSLOT_1);
            continue;
        }
        switch(action.kind){case NAUTILUS_INTERACT:interact();break;case NAUTILUS_PLANT:plant();break;
            case NAUTILUS_PRIMARY_ACTION:primary_action(action.locked_id);break;
            case NAUTILUS_HEAVY_ATTACK:primary_action(action.locked_id,true);break;
            case NAUTILUS_ATTACK_PRESS:attack_press(action.locked_id);break;
            case NAUTILUS_ATTACK_RELEASE:attack_release();break;
            case NAUTILUS_JUMP:jump();break;
            case NAUTILUS_JUMP_PRESS:press_jump();break;
            case NAUTILUS_BUY_BERRY:case NAUTILUS_SELL_BERRY:case NAUTILUS_BUY_SEED:case NAUTILUS_BUY_TOOL:trade(action.kind);break;
            case NAUTILUS_EQUIP_TOOL:equip_tool();break;
            case NAUTILUS_EQUIP_BASIC_TOOL:equip_tool(false);break;
            case NAUTILUS_GATHER_WOOD:gather(NAUTILUS_WOOD);break;
            case NAUTILUS_GATHER_STONE:gather(NAUTILUS_STONE);break;
            case NAUTILUS_CRAFT_BENCH:craft(NAUTILUS_BENCH);break;
            case NAUTILUS_CRAFT_CABIN:craft(NAUTILUS_CABIN);break;
            case NAUTILUS_PLACE_BENCH:place_building(NAUTILUS_BENCH);break;
            case NAUTILUS_PLACE_CABIN:place_building(NAUTILUS_CABIN);break;
            case NAUTILUS_REMOVE_BUILDING:remove_building();break;
            default:break;}
    }
    if(attack_input_held_){
        if(!action_policies_.attack.permits(action_tags())){if(preparing_attack())cancel_attack();else clear_attack_input();}
        else attack_hold_s_=std::min(inventory_system_.worn(0)==NAUTILUS_GEAR_BOW+1?config_.bow_draw_s:config_.attack_charge_max_s,attack_hold_s_+dt);
    }
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    if((flags_&NAUTILUS_INPUT_JUMP_HELD)&&!air_jump_press_&&height_<=0&&vertical_speed_==0&&dodge_elapsed()<0&&guard_stun_<=0&&
        !buffered_dodge()&&!(flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))&&can_cancel_attack(NAUTILUS_CANCEL_JUMP))
        jump_charge_s_=std::min(config_.jump_hold_max_s,jump_charge_s_+dt);
    else jump_charge_s_=0;
    // 有缓冲的连击优先于普通移动取消，避免按方向键时丢掉下一段。
    if(walk_&&attack_remaining()>0&&!buffered_attack()&&!buffered_dodge()&&can_cancel_attack(NAUTILUS_CANCEL_MOVE))cancel_attack();
}
}
