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
const AttackDefinition* Game::entry_attack(uint32_t gear,bool heavy) const noexcept{
    // 以实际穿戴的物品解析动作集；换装成功后下一次请求自然读取新能力。
    return ability_system_.resolve(NAUTILUS_PLAYER,weapon_system_.profile(gear).moveset_index,heavy).attack;
}
bool Game::spend_stamina(double amount){
    const auto player=value(characters_.get_snapshot(actors_[0].id));
    if(player.stamina+1e-6<amount)return false;
    if(amount>0){
        value(characters_.apply_stamina_delta(player.id,-static_cast<float>(amount)));
        combat_state().stamina_regen_delay_=config_.stamina_regen_delay_s;
    }
    return true;
}
gamekit::action::Tags Game::action_tags() const noexcept{
    namespace tag=nautilus::action_tags;
    // 玩家死亡在同一固定步内重生；当前有效会话始终拥有存活玩家。
    gamekit::action::Tags tags=tag::alive;
    tags|=(player_actor().height_>0||player_actor().vertical_speed_!=0)?tag::airborne:tag::grounded;
    if(combat_state().guard_stun_>0)tags|=tag::staggered;
    if(player_state().flags_&NAUTILUS_INPUT_SECONDARY)tags|=tag::guard_input;
    if(player_state().flags_&NAUTILUS_INPUT_CROUCH)tags|=tag::crouch_input;
    if(player_state().flags_&NAUTILUS_INPUT_JUMP_HELD)tags|=tag::jump_held;
    if(attack_remaining()>0)tags|=tag::attacking;
    if(dodge_elapsed()>=0)tags|=tag::evading;
    if(player_state().walk_||player_state().steer_)tags|=tag::moving;
    if(player_actor().stance_==NAUTILUS_SPRINT)tags|=tag::sprinting;
    if(player_actor().stance_==NAUTILUS_GUARD)tags|=tag::guard_pose;
    if(player_actor().stance_==NAUTILUS_CROUCH)tags|=tag::crouch_pose;
    return tags;
}
double Game::attack_remaining() const noexcept{
    const auto& t=player_actor().body_actions.timeline;
    if(preparing_attack())return std::max(.02,t.remaining()); // 满蓄力仍占用全身动作组，直到释放
    return t.id()==NAUTILUS_PRIMARY_ACTION?t.remaining():0.;
}
double Game::dodge_elapsed() const noexcept{
    const auto& t=player_actor().body_actions.timeline;
    return t.id()==NAUTILUS_DODGE_FORWARD||t.id()==NAUTILUS_STEP_EVADE?t.elapsed():-1.;
}
bool Game::buffered_attack() const noexcept{
    const auto* entry=player_actor().body_actions.buffer.peek();
    return entry&&(entry->payload.kind==NAUTILUS_PRIMARY_ACTION||entry->payload.kind==NAUTILUS_HEAVY_ATTACK);
}
bool Game::buffered_dodge() const noexcept{
    const auto* entry=player_actor().body_actions.buffer.peek();
    return entry&&(entry->payload.kind==NAUTILUS_DODGE_FORWARD||entry->payload.kind==NAUTILUS_STEP_EVADE);
}
void Game::clear_attack_buffer() noexcept{
    if(buffered_attack())player_actor().body_actions.buffer.clear();
}
uint32_t Game::attack_cancel_mask() const noexcept{
    if(preparing_attack())return NAUTILUS_CANCEL_DODGE|NAUTILUS_CANCEL_GUARD;
    if(!combat_state().attack_definition_||attack_remaining()<=0)return 0;
    const auto& t=player_actor().body_actions.timeline;
    const auto mask=combat_state().attack_definition_->cancel_actions;
    // 具体窗口由动作配置换算，通用模块统一判定左闭右开边界。
    const std::array<gamekit::action::CancelWindow,3> windows{{
        {combat_state().attack_definition_->cancel_windup?mask&uint32_t(NAUTILUS_CANCEL_GUARD):0u,0.,combat_state().attack_windup_},
        {mask&~uint32_t(NAUTILUS_CANCEL_DODGE),t.duration()-combat_state().attack_definition_->cancel_recovery_s,t.duration()},
        {mask&uint32_t(NAUTILUS_CANCEL_DODGE),0.,t.duration()*config_.attack_dodge_cancel_phase}
    }};
    auto allowed=gamekit::action::cancel_mask(t.elapsed(),windows);
    if(combat_state().melee_step_m_>0)allowed|=mask&NAUTILUS_CANCEL_DODGE;
    return allowed;
}
bool Game::can_cancel_attack(uint32_t action) const noexcept{
    if(attack_remaining()<=0)return true;
    // 业务判断与快照共用取消窗口，不在每步复制动作字符串。
    return (attack_cancel_mask()&action)!=0;
}
void Game::begin_combat_debug() noexcept{
    const auto serial=combat_state().attack_debug_.serial+1;
    combat_state().attack_debug_={};combat_state().attack_debug_.serial=serial;combat_state().attack_debug_.status=NAUTILUS_DEBUG_RUNNING;
    combat_state().attack_debug_.attack_range_m=attack_range();
}
void Game::cancel_attack() noexcept{
    combat_state().bow_sight_.reset();
    if(combat_state().attack_debug_.status==NAUTILUS_DEBUG_RUNNING){
        combat_state().attack_debug_.status=NAUTILUS_DEBUG_CANCELLED;
        if(melee_target_index())combat_state().attack_debug_.target_distance_m=distance(actors_[0].pose.p,actors_[*melee_target_index()].pose.p);
        combat_state().last_attack_debug_=combat_state().attack_debug_;
    }
    if(player_actor().body_actions.timeline.id()==NAUTILUS_PRIMARY_ACTION||preparing_attack())player_actor().body_actions.timeline.cancel();
    clear_attack_input();
    combat_state().melee_step_m_=0;combat_state().melee_target_.reset();combat_state().gather_target_.reset();combat_state().attack_hits_.clear();
    combat_state().attack_definition_=nullptr;clear_attack_buffer();combat_state().combo_step_=0;
    combat_state().attack_resolved_=combat_state().attack_heavy_=combat_state().attack_counter_=combat_state().attack_landed_=false;
}
bool Game::start_attack(const AttackDefinition& definition,uint64_t locked_id,uint32_t combo_step,bool prepared,double prefix){
    const double duration=definition.windup_s+definition.active_s+definition.recovery_s;
    const auto tags=action_tags();
    if(!owns_action(inventory_system_.worn(0),definition)||!player_actor().body_actions.timeline.can_start(NAUTILUS_PRIMARY_ACTION,duration,action_policies_.attack,tags))return false;
    if(!spend_stamina(definition.stamina_cost))return false;
    require(player_actor().start_action({NAUTILUS_PRIMARY_ACTION,locked_id,{},player_actor().id},duration,action_policies_.attack,tags),"start attack timeline");
    if(!prepared){combat_state().melee_step_m_=0;combat_state().melee_target_.reset();combat_state().gather_target_.reset();}
    combat_state().attack_definition_=&definition;combat_state().combo_step_=combo_step;
    combat_state().attack_gear_=inventory_system_.worn(0);combat_state().attack_resolved_=false;combat_state().attack_heavy_=definition.heavy;combat_state().attack_landed_=false;combat_state().attack_hits_.clear();
    combat_state().attack_windup_=definition.windup_s;combat_state().attack_active_=definition.active_s;combat_state().attack_recovery_=definition.active_s+definition.recovery_s;
    combat_state().attack_damage_scale_=definition.damage_scale;combat_state().attack_impact_scale_=definition.impact_scale;
    combat_state().attack_counter_=combat_state().counter_left_>0&&!has_projectile(combat_state().attack_gear_);
    if(combat_state().attack_counter_){combat_state().attack_damage_scale_*=config_.counter_damage_scale;combat_state().counter_left_=0;}
    if(!prepared)begin_combat_debug();
    if(!prepared&&!has_projectile(combat_state().attack_gear_))select_melee_target(locked_id);
    if(prepared){
        // 从已展示的准备进度继续，绝不从动画起点重新播放前摇。
        player_actor().body_actions.timeline.advance(definition.windup_s*std::clamp(prefix,0.,.85));
        if(definition.heavy)combat_state().attack_damage_scale_*=std::lerp(1.,std::max(1.,config_.attack_charge_damage_max/definition.damage_scale),
            std::clamp((preparation_hold()-config_.attack_hold_threshold_s)/(config_.attack_charge_max_s-config_.attack_hold_threshold_s),0.,1.));
    }
    if(has_projectile(combat_state().attack_gear_)&&prepared){
        loose_arrow(std::clamp(preparation_hold()/projectile_draw(combat_state().attack_gear_),0.,1.));
        player_actor().body_actions.timeline.advance(std::max(0.,combat_state().attack_windup_-player_actor().body_actions.timeline.elapsed()));
    }
    say(NAUTILUS_SWING);
    return true;
}
void Game::consume_buffered_attack(){
    if(!buffered_attack()||player_actor().body_actions.timeline.active())return;
    const auto next=*player_actor().body_actions.buffer.take();
    if(next.actor_id!=player_actor().id)return;
    const bool heavy=next.kind==NAUTILUS_HEAVY_ATTACK;
    const auto* definition=!heavy&&combat_state().attack_definition_&&!combat_state().attack_definition_->next_action.empty()
        ?next_attack(*combat_state().attack_definition_):nullptr;
    const uint32_t next_step=definition?combat_state().combo_step_+1:1;
    if(!definition)definition=entry_attack(inventory_system_.worn(0),heavy);
    if(definition)start_attack(*definition,next.locked_id,next_step);
}
bool Game::preparing_attack() const noexcept{return player_actor().body_actions.timeline.id()==NAUTILUS_ATTACK_PRESS;}
void Game::clear_attack_input() noexcept{
    combat_state().attack_input_held_=combat_state().attack_release_pending_=false;combat_state().attack_hold_s_=combat_state().attack_released_hold_s_=combat_state().attack_approach_s_=0;combat_state().attack_press_target_=0;
}
bool Game::begin_attack_prepare(uint64_t locked_id,bool chain){
    const auto* definition=entry_attack(inventory_system_.worn(0),false);
    uint32_t combo=1;
    if(chain&&combat_state().attack_definition_&&owns_action(inventory_system_.worn(0),*combat_state().attack_definition_)&&!combat_state().attack_definition_->next_action.empty()){
        if(const auto* next=next_attack(*combat_state().attack_definition_)){definition=next;combo=combat_state().combo_step_+1;}
    }
    if(!definition||buffered_dodge()||!player_actor().body_actions.timeline.can_start(NAUTILUS_ATTACK_PRESS,config_.attack_charge_max_s,action_policies_.attack,action_tags()))return false;
    if(!player_actor().start_action({NAUTILUS_ATTACK_PRESS,locked_id,{},player_actor().id},config_.attack_charge_max_s,action_policies_.attack,action_tags()))return false;
    combat_state().melee_step_m_=0;combat_state().melee_target_.reset();combat_state().gather_target_.reset();combat_state().attack_hits_.clear();
    combat_state().attack_definition_=definition;combat_state().attack_gear_=inventory_system_.worn(0);combat_state().combo_step_=combo;
    combat_state().attack_heavy_=combat_state().attack_counter_=combat_state().attack_resolved_=combat_state().attack_landed_=false;
    combat_state().attack_approach_s_=0;begin_combat_debug();
    if(!has_projectile(combat_state().attack_gear_))select_melee_target(locked_id);
    return true;
}
void Game::attack_press(uint64_t locked_id){
    if(has_projectile(inventory_system_.worn(0))&&player_actor().body_actions.timeline.active())return;
    if(switching()||combat_state().attack_input_held_||buffered_dodge()||
       !entry_attack(inventory_system_.worn(0),false)||!action_policies_.attack.permits(action_tags()))return;
    combat_state().attack_input_held_=true;combat_state().attack_hold_s_=0;combat_state().attack_press_target_=locked_id;
    // 已提交的挥击不能被下一次按下打断；释放时进入原有单槽连击缓冲。
    if(!player_actor().body_actions.timeline.active()&&!begin_attack_prepare(locked_id))clear_attack_input();
}
void Game::attack_release(){
    if(!combat_state().attack_input_held_)return; // 被闪避、格挡或暂停取消后的释放无效
    combat_state().attack_input_held_=false;
    if(preparing_attack()&&!combat_state().attack_release_pending_){combat_state().attack_released_hold_s_=combat_state().attack_hold_s_;combat_state().attack_release_pending_=true;return;}
    const bool heavy=combat_state().attack_hold_s_+1e-9>=config_.attack_hold_threshold_s&&entry_attack(inventory_system_.worn(0),true)!=nullptr;
    const auto target=combat_state().attack_press_target_;
    // 前一个短按已释放但还在接敌/准备时，也允许保存一次后继攻击。
    combat_state().attack_hold_s_=0;combat_state().attack_press_target_=0;
    primary_action(target,heavy);
}
double Game::preparation_fraction() const noexcept{
    if(!preparing_attack())return 0;
    if(has_projectile(combat_state().attack_gear_))return std::clamp(preparation_hold()/projectile_draw(combat_state().attack_gear_),0.,1.);
    const double settle=std::clamp(player_actor().body_actions.timeline.elapsed()/config_.attack_prepare_min_s,0.,1.);
    const double charge=std::clamp(preparation_hold()/config_.attack_charge_max_s,0.,1.);
    // 至少完成一次短准备；蓄力姿态始终停在有效命中之前。
    return .85*settle*std::max(.55,charge);
}
void Game::update_attack_prepare(double dt,bool approaching){
    if(!preparing_attack())return;
    if(approaching)return; // 走到目标前才开始准备姿态
    player_actor().body_actions.timeline.advance(dt);
    if(melee_target_index()){
        auto& player=actors_[0];const auto& target=actors_[*melee_target_index()];
        if(target.mode!=NAUTILUS_REST&&distance(player.pose.p,target.pose.p)>.001&&
           distance(player.pose.p,target.pose.p)<=config_.melee_assist_range_m&&visible(player.pose.p,target.pose.p)){
            const auto desired=toward(player.pose.p,target.pose.p);
            Pose right=player.pose;turn(right,std::numbers::pi/2);
            const auto angle=std::atan2(dot(right.f,desired),dot(player.pose.f,desired));
            turn(player.pose,std::clamp(angle,-config_.turn_speed*dt*3.,config_.turn_speed*dt*3.));
        }
        combat_state().swing_from_=combat_state().swing_toward_=player.pose.f;
    }
    if(!combat_state().attack_release_pending_||(!has_projectile(combat_state().attack_gear_)&&player_actor().body_actions.timeline.elapsed()+1e-9<config_.attack_prepare_min_s))return;
    const auto* definition=combat_state().attack_definition_;
    uint32_t combo=combat_state().combo_step_;
    if(preparation_hold()+1e-9>=config_.attack_hold_threshold_s)
        if(const auto* heavy=entry_attack(inventory_system_.worn(0),true)){definition=heavy;combo=1;}
    const double prefix=preparation_fraction();
    player_actor().body_actions.timeline.cancel();
    const bool started=definition&&start_attack(*definition,combat_state().attack_press_target_,combo,true,prefix);
    if(!started)cancel_attack();
    else{
        // 已缓存的下一击及尚未松开的下一次按键保留，当前释放数据清空。
        combat_state().attack_release_pending_=false;combat_state().attack_released_hold_s_=combat_state().attack_approach_s_=0;
        if(!combat_state().attack_input_held_){combat_state().attack_hold_s_=0;combat_state().attack_press_target_=0;}
    }
}
void Game::primary_action(uint64_t locked_id,bool heavy){
    const auto* definition=entry_attack(inventory_system_.worn(0),heavy);
    if(!definition||buffered_dodge()||!action_policies_.attack.permits(action_tags()))return;
    if(preparing_attack()){
        if(combat_state().attack_release_pending_)player_actor().body_actions.buffer.offer(ActorCommand{static_cast<uint32_t>(heavy?NAUTILUS_HEAVY_ATTACK:NAUTILUS_PRIMARY_ACTION),locked_id,{},player_actor().id},action_policies_.attack.priority);
        return;
    }
    if(attack_remaining()>0){
        // buffer_s 表示允许缓存时的最大剩余攻击时间，默认覆盖完整攻击周期。
        // 接敌冻结 swing，已缓存输入随当前动作保留；多次点击不无限排队或重复消耗体力。
        if(combat_state().attack_definition_&&combat_state().attack_definition_->buffer_s>0&&
           attack_remaining()<=combat_state().attack_definition_->buffer_s+1e-9)
            player_actor().body_actions.buffer.offer(ActorCommand{static_cast<uint32_t>(heavy?NAUTILUS_HEAVY_ATTACK:NAUTILUS_PRIMARY_ACTION),locked_id,{},player_actor().id},action_policies_.attack.priority);
        return;
    }
    start_attack(*definition,locked_id,1);
}
uint32_t Game::player_action_mode() const noexcept{
    if(combat_state().guard_stun_>0)return NAUTILUS_PLAYER_STAGGER;
    if(dodge_elapsed()>=0)return NAUTILUS_PLAYER_DODGE;
    if(attack_remaining()>0)return NAUTILUS_PLAYER_ATTACK;
    if(player_actor().height_>0||player_actor().vertical_speed_>0)return NAUTILUS_PLAYER_AIRBORNE;
    if(player_actor().stance_==NAUTILUS_GUARD)return NAUTILUS_PLAYER_GUARD;
    return player_state().walk_||player_state().steer_?NAUTILUS_PLAYER_MOVE:NAUTILUS_PLAYER_IDLE;
}
void Game::press_jump(){
    player_state().air_jump_press_=player_actor().height_>0||player_actor().vertical_speed_!=0;
    if(!player_state().air_jump_press_||!player_state().air_jump_ready_||combat_state().guard_stun_>0||dodge_elapsed()>=0||attack_remaining()>0||
       (player_state().flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH)))return;
    player_actor().vertical_speed_=config_.jump_speed;
    player_state().air_jump_ready_=false;
}
void Game::jump(){
    // 起跳命令代表释放空格，先取出并清空蓄力，失败时也不保留旧输入。
    const double charge=std::clamp(player_state().jump_charge_s_/config_.jump_hold_max_s,0.,1.);
    player_state().jump_charge_s_=0;
    // 空中按下已经处理，即使一直按到落地，松键也不再触发地面跳。
    if(player_state().air_jump_press_){player_state().air_jump_press_=false;return;}
    if(!action_policies_.jump.permits(action_tags()))return;
    if(buffered_dodge()||!can_cancel_attack(NAUTILUS_CANCEL_JUMP))return;
    if(attack_remaining()>0)cancel_attack();
    // 蓄力只改变起跳初速度；竖直积分继续由现有运动执行器负责。
    player_actor().vertical_speed_=std::lerp(config_.jump_min_speed,config_.jump_speed,charge);
    player_state().air_jump_ready_=true;
}
double Game::dodge_duration() const noexcept{
    return player_actor().body_actions.timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
}
double Game::dodge_invulnerability() const noexcept{
    return player_actor().body_actions.timeline.id()==NAUTILUS_STEP_EVADE?config_.step_dodge_invulnerable_s:config_.dodge_invulnerable_s;
}
bool Game::dodge(uint32_t kind,std::optional<Vec3> direction){
    if(switching()||(player_state().flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH)))return false;
    // 两种闪避共用一个槽。后半段、空中、硬直或已在闪避时，等待当前动作完成。
    if(!action_policies_.evade.permits(action_tags())||!can_cancel_attack(NAUTILUS_CANCEL_DODGE)){
        player_actor().body_actions.buffer.offer(ActorCommand{kind,0,direction,player_actor().id},action_policies_.evade.priority);
        return true;
    }
    const double cost=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_stamina:config_.dodge_stamina;
    if(!spend_stamina(cost))return false;
    // 成功开始才扣体力；已提交伤害保留，剩余命中与连击全部取消。
    cancel_attack();player_actor().body_actions.buffer.clear();
    auto& player=actors_[0];
    Vec3 desired=direction?(dot(*direction,*direction)>0?*direction:scale(player.pose.f,-1)):player.pose.f;
    player_state().dodge_direction_=toward(player.pose.p,desired);
    // 位移方向与业务朝向完全分离；翻滚的临时转身仅由表现层处理。
    const double duration=kind==NAUTILUS_STEP_EVADE?config_.step_dodge_duration_s:config_.dodge_duration_s;
    require(player_actor().start_action({kind,0,direction,player_actor().id},duration,action_policies_.evade,action_tags()),"start evade timeline");
    return true;
}
double Game::dodge_progress(double elapsed) const noexcept{
    const double t=std::clamp(elapsed/dodge_duration(),0.,1.);
    // 闪身使用平滑加减速；翻滚按真实动作的累计根位移比例推进。
    if(player_actor().body_actions.timeline.id()==NAUTILUS_STEP_EVADE)return t*t*(3-2*t);
    const auto& curve=config_.dodge_curve;
    const double x=t*(curve.size()-1);
    const size_t i=static_cast<size_t>(x);
    if(i+1>=curve.size())return curve.back();
    return std::lerp(curve[i],curve[i+1],x-i);
}
void Game::process_action_requests(double dt){
    if(dodge_elapsed()>=0&&player_actor().body_actions.timeline.complete())player_actor().body_actions.timeline.finish();
    // 一次动作只保存一个后续闪避；已缓存时，本固定步新增的重复闪避全部丢弃。
    std::erase_if(player_state().actions_,[&](const ActorCommand& a){return a.actor_id!=player_actor().id;});
    const auto is_evade=[](const ActorCommand& a){return a.kind==NAUTILUS_DODGE_FORWARD||a.kind==NAUTILUS_STEP_EVADE;};
    const auto evade=std::find_if(player_state().actions_.begin(),player_state().actions_.end(),is_evade);
    std::optional<ActorCommand> incoming;
    if(evade!=player_state().actions_.end())incoming=*evade;
    std::erase_if(player_state().actions_,is_evade);
    const bool guarding=(player_state().flags_&NAUTILUS_INPUT_SECONDARY)!=0;
    if((player_state().flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))&&buffered_dodge())player_actor().body_actions.buffer.clear();
    if(buffered_dodge()){
        if(!player_actor().body_actions.timeline.active()&&action_policies_.evade.permits(action_tags())){
            const auto next=*player_actor().body_actions.buffer.take();if(next.actor_id==player_actor().id)dodge(next.kind,next.dodge_direction);
        }
    }else if(incoming)dodge(incoming->kind,incoming->dodge_direction);
    // 缓存闪避优先于攻击缓冲，且在后半段等待自然完成，不被普通移动/格挡抢占。
    if(guarding&&attack_remaining()>0&&!buffered_dodge()&&can_cancel_attack(NAUTILUS_CANCEL_GUARD)&&!player_actor().height_&&dodge_elapsed()<0)cancel_attack();
    if(buffered_attack()){
        if(guarding)clear_attack_buffer();
        else if(attack_remaining()<=0)consume_buffered_attack();
    }
    // 本固定步有待处理动作时先不恢复体力，避免攻击开始帧既恢复又扣除。
    if(player_state().actions_.empty()&&attack_remaining()<=0&&!buffered_attack()&&!guarding&&dodge_elapsed()<0&&
        !(player_state().walk_&&(player_state().flags_&NAUTILUS_INPUT_SPRINT))&&combat_state().stamina_regen_delay_<=0){
        const auto player=value(characters_.get_snapshot(actors_[0].id));
        if(player.stamina<player.effective_attributes.max_stamina)
            value(characters_.apply_stamina_delta(player.id,static_cast<float>(config_.stamina_regen_mps*dt)));
    }
    while(!player_state().actions_.empty()){
        const auto action=player_state().actions_.front();player_state().actions_.pop_front();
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
    if(combat_state().attack_input_held_){
        if(!action_policies_.attack.permits(action_tags())){if(preparing_attack())cancel_attack();else clear_attack_input();}
        else combat_state().attack_hold_s_=std::min(has_projectile(inventory_system_.worn(0))?projectile_draw(inventory_system_.worn(0)):config_.attack_charge_max_s,combat_state().attack_hold_s_+dt);
    }
    // 地面按住只累计蓄力，松开命令在上面的动作处理阶段消费此前的时间。
    if((player_state().flags_&NAUTILUS_INPUT_JUMP_HELD)&&!player_state().air_jump_press_&&player_actor().height_<=0&&player_actor().vertical_speed_==0&&dodge_elapsed()<0&&combat_state().guard_stun_<=0&&
        !buffered_dodge()&&!(player_state().flags_&(NAUTILUS_INPUT_SECONDARY|NAUTILUS_INPUT_CROUCH))&&can_cancel_attack(NAUTILUS_CANCEL_JUMP))
        player_state().jump_charge_s_=std::min(config_.jump_hold_max_s,player_state().jump_charge_s_+dt);
    else player_state().jump_charge_s_=0;
    // 有缓冲的连击优先于普通移动取消，避免按方向键时丢掉下一段。
    if(player_state().walk_&&attack_remaining()>0&&!buffered_attack()&&!buffered_dodge()&&can_cancel_attack(NAUTILUS_CANCEL_MOVE))cancel_attack();
}
}
