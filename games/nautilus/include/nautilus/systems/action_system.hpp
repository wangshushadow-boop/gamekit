#pragma once
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/action/locomotion_actions.hpp"
#include "nautilus/systems/action/equipment_actions.hpp"

namespace nautilus {
// 统一动作请求入口及跨域调度。执行组件均使用明确角色实例，不反向依赖本类。
class ActionSystem {
public:
    ActionSystem(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        ActionPolicies policies,StatusRules status,ActionEffects effects,ActorSpatialRules spatial)
        :ActionSystem(config,actors,ActionAccess::authority(characters,inventory),weapons,abilities,policies,status,effects,spatial){}
    ActionSystem(const Config& config,ActorRegistry& actors,ActionAccess access,
        const WeaponSystem& weapons,const AbilitySystem& abilities,ActionPolicies policies,StatusRules status,ActionEffects effects,ActorSpatialRules spatial)
        :ctx_{config,actors,std::move(access),weapons,abilities,policies,status,effects,spatial}{}
    const ActorSpatialRules& spatial_rules()const noexcept{return ctx_.spatial_;}
    ActionSystem(const ActionSystem&)=delete;
    ActionSystem& operator=(const ActionSystem&)=delete;
    void set_world_query(ActorWorldQuery world)noexcept{ctx_.world_=world;}
    void set_policies(ActionPolicies policies){ctx_.action_policies_=policies;}
    void set_status_rules(StatusRules rules){ctx_.status_rules_=rules;}
    double dodge_elapsed(const ActorRuntime& actor) const noexcept{return queries_.dodge_elapsed(actor);}
    void cancel_attack(ActorRuntime& actor) noexcept{return abilities_.cancel_attack(actor);}
    bool preparing_attack(const ActorRuntime& actor) const noexcept{return queries_.preparing_attack(actor);}
    double dodge_duration(const ActorRuntime& actor) const noexcept{return queries_.dodge_duration(actor);}
    double dodge_progress(const ActorRuntime& actor, double elapsed) const noexcept{return queries_.dodge_progress(actor,elapsed);}
    bool jump_charge_allowed(const ActorRuntime& actor)const {
        return actor.control&&(actor.control->flags_&NAUTILUS_INPUT_JUMP_HELD)&&
               locomotion_.jump_charge_gate(actor).decide(queries_.actor_tags(actor))==Admission::start;
    }
    void process_action_requests(ActorRuntime& actor, double dt);
    CommandGate sprint_gate(const ActorRuntime& actor,double dt) const {
        return ctx_.stamina_gate({policies().sprint,Admission::start},actor,ctx_.config_.sprint_stamina_per_s*dt);
    }
    static CommandGate crouch_gate() noexcept{return {{0,action_tags::grounded,0},Admission::start};}
    double movement_scale(const ActorRuntime& actor,bool bow_aim)const noexcept{
        const auto& combat=*actor.combat;
        if(queries_.attack_remaining(actor)<=0||actor.attack_motion.approaching()||bow_aim)return 1.;
        return combat.attack_definition_?combat.attack_definition_->movement_scale:0.;
    }
    nautilus_attack_state attack_state(const ActorRuntime& actor)const noexcept{return queries_.attack_state(actor);}
    void tick_actor_status(ActorRuntime& actor,double dt) noexcept;
    nautilus_error queue_switch(ActorRuntime& actor,uint64_t item);
    bool request_switch(ActorRuntime& actor,uint64_t item){return equipment_.request_switch(actor,item);}
    bool select_quickslot(ActorRuntime& actor,uint32_t index){
        if(index>=actor.quickslots().size())return false;
        const auto item=actor.quickslots()[index];if(!item)return false;
        const bool accepted=request_switch(actor,item);
        if(!accepted&&!ctx_.access_.item_gear(actor.id,item))actor.quickslots()[index]=0;
        return accepted;
    }
    void update_switch(ActorRuntime& actor,double dt){return equipment_.update_switch(actor,dt);}
    double switch_phase(const ActorRuntime& actor)const noexcept{return queries_.switch_phase(actor);}
    const ActionPolicies& policies()const noexcept{return queries_.policies();}
    const StatusRules& status_rules()const noexcept{return queries_.status_rules();}
    void pause(ActorRuntime& actor);
    bool spend_stamina(ActorRuntime& actor,double amount){return ctx_.spend_stamina(actor,amount);}
    bool can_attack(ActorId source,ActorId target)const{return queries_.can_attack(source,target);}
    ActionRequestResult target_admission(const AbilityRequest& request)const;
    ActionRequestResult request_ability(const AbilityRequest& request);
    ActionRequestResult submit_ability(const ActorCommand& command){
        const auto request=decode_ability_request(command);
        return request?request_ability(*request):ActionRequestResult(false);
    }
    AbilityExecution execution(const ActorRuntime& actor)const noexcept{return queries_.execution(actor);}
    AbilityOptions ability_options(const ActorRuntime& actor,uint64_t preview_item=0)const{return queries_.ability_options(actor,preview_item);}
    double threat_range(const ActorRuntime& actor)const noexcept{return queries_.threat_range(actor);}
    void finish_ability(ActorRuntime& actor){return abilities_.finish_ability(actor);}
    void interrupt_innate(ActorRuntime& actor,double duration){return abilities_.interrupt_innate(actor,duration);}
    AbilityKind update_sustained(ActorRuntime& actor,double dt){return abilities_.update_sustained(actor,dt);}
    void stop_sustained(ActorRuntime& actor)noexcept{return abilities_.stop_sustained(actor);}
    bool guard_active(const ActorRuntime& actor)const noexcept{return queries_.guard_active(actor);}
    bool perfect_guard(const ActorRuntime& actor)const noexcept{return queries_.perfect_guard(actor);}
    void consume_guard(ActorRuntime& actor,bool perfect,double impact_scale);
    bool aim_active(const ActorRuntime& actor)const noexcept{return queries_.aim_active(actor);}
    double attack_remaining(const ActorRuntime& actor)const noexcept{return queries_.attack_remaining(actor);}
    double attack_range(const ActorRuntime& actor)const noexcept{return queries_.attack_range(actor);}
    std::optional<size_t> melee_target_index(const ActorRuntime& actor)const noexcept{return queries_.melee_target_index(actor);}
    bool any_attack_active()const noexcept{return queries_.any_attack_active();}
    void clear_definition_references()noexcept{return abilities_.clear_definition_references();}
    uint32_t worn(const ActorRuntime& actor,uint32_t slot)const noexcept{return queries_.worn(actor,slot);}
    const AttackDefinition* entry_attack(const ActorRuntime& actor,bool heavy,InputChannel channel=InputChannel::primary)const noexcept{return queries_.entry_attack(actor,heavy,channel);}
    ResolvedBinding binding(const ActorRuntime& actor,InputChannel channel)const noexcept{return queries_.binding(actor,channel);}
    InputChannel preferred_attack_channel(const ActorRuntime& actor)const noexcept{return queries_.preferred_attack_channel(actor);}
    uint32_t preferred_attack_gear(const ActorRuntime& actor)const noexcept{return queries_.preferred_attack_gear(actor);}
    uint32_t guard_gear(const ActorRuntime& actor)const noexcept{return queries_.guard_gear(actor);}
    uint32_t movement_attack_gear(const ActorRuntime& actor)const noexcept{return queries_.movement_attack_gear(actor);}
    bool has_projectile(uint32_t gear) const noexcept{return queries_.has_projectile(gear);}
    gamekit::action::Tags actor_tags(const ActorRuntime& actor) const noexcept{return queries_.actor_tags(actor);}
    void clear_actor_actions(ActorRuntime& actor);
private:
    friend class ActorSimulation;
    bool advance_innate(ActorRuntime& actor,double dt){return abilities_.advance_innate(actor,dt);}
    void finish_contact(ActorRuntime& actor,bool obstructed=false){return abilities_.finish_contact(actor,obstructed);}
    // 仅共享角色阶段调用，机制层及适配器不能另行推进动作时钟。
    ActorMotionInput motion_input(ActorRuntime&,ActorMotionFacts);
    AttackMotionFacts attack_motion_facts(const ActorRuntime&) const noexcept;
    bool prepare_weapon(ActorRuntime&,bool approaching);
    MotionIntent prepare_motion(ActorRuntime& actor,double dt,double walk_speed,double environment_scale,bool projectile);
    DodgeMotion begin_dodge_step(ActorRuntime& actor,double dt);
    AbilityTick advance_weapon(ActorRuntime& actor,double dt,bool approaching){return abilities_.advance_weapon(actor,dt,approaching);}
    void apply_guard_stun(ActorRuntime& actor,double duration);
    ActionContext ctx_;
    ActionQueries queries_{ctx_};
    AbilityActions abilities_{ctx_,queries_};
    LocomotionActions locomotion_{ctx_,queries_,abilities_};
    EquipmentActions equipment_{ctx_,queries_,abilities_};
};
}
