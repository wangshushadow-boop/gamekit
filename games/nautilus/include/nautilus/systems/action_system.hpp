#pragma once
#include "nautilus/systems/action/locomotion_actions.hpp"
#include "nautilus/systems/action/equipment_actions.hpp"

namespace nautilus {
// 每条记录表示该输入此刻可以立即播放；缓冲和拒绝都不产生预播。
struct PlayerActionPreview {
    struct Entry { uint32_t command;std::string clip;double duration; };
    std::vector<Entry> commands;
    uint32_t flags=0;
    bool airborne=false;
};
// 统一动作请求入口及跨域调度。执行组件均使用明确角色实例，不反向依赖本类。
class ActionSystem {
public:
    ActionSystem(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        const SpatialSystem& spatial,ActionPolicies policies,StatusRules status,ActionEffects effects)
        :ctx_{config,actors,characters,inventory,weapons,abilities,spatial,policies,status,effects}{}
    ActionSystem(const ActionSystem&)=delete;
    ActionSystem& operator=(const ActionSystem&)=delete;
    void set_policies(ActionPolicies policies){ctx_.action_policies_=policies;}
    void set_status_rules(StatusRules rules){ctx_.status_rules_=rules;}
    double dodge_elapsed(const ActorRuntime& actor) const noexcept{return queries_.dodge_elapsed(actor);}
    void cancel_attack(ActorRuntime& actor) noexcept{return abilities_.cancel_attack(actor);}
    bool preparing_attack(const ActorRuntime& actor) const noexcept{return queries_.preparing_attack(actor);}
    double dodge_duration(const ActorRuntime& actor) const noexcept{return queries_.dodge_duration(actor);}
    double dodge_progress(const ActorRuntime& actor, double elapsed) const noexcept{return queries_.dodge_progress(actor,elapsed);}
    void process_action_requests(ActorRuntime& actor, double dt);
    PlayerActionPreview player_preview(const ActorRuntime& actor) const;
    bool can_sprint(const ActorRuntime& actor,double dt) const {
        return policies().sprint.permits(actor_tags(actor))&&ctx_.has_stamina(actor,ctx_.config_.sprint_stamina_per_s*dt);
    }
    bool can_crouch(const ActorRuntime& actor) const noexcept{return !actor.height_;}
    double movement_scale(const ActorRuntime& actor,bool bow_aim)const noexcept{
        const auto& combat=*actor.combat;
        if(queries_.attack_remaining(actor)<=0||combat.melee_step_m_>0||bow_aim)return 1.;
        return combat.attack_definition_?combat.attack_definition_->movement_scale:0.;
    }
    nautilus_attack_state attack_state(const ActorRuntime& actor)const noexcept{return queries_.attack_state(actor);}
    void tick_actor_status(ActorRuntime& actor,double dt) noexcept;
    bool request_switch(ActorRuntime& actor,uint64_t item){return equipment_.request_switch(actor,item);}
    void update_switch(ActorRuntime& actor,double dt){return equipment_.update_switch(actor,dt);}
    double switch_phase(const ActorRuntime& actor)const noexcept{return queries_.switch_phase(actor);}
    const ActionPolicies& policies()const noexcept{return queries_.policies();}
    const StatusRules& status_rules()const noexcept{return queries_.status_rules();}
    void pause(ActorRuntime& actor);
    bool spend_stamina(ActorRuntime& actor,double amount){return ctx_.spend_stamina(actor,amount);}
    bool can_attack(ActorId source,ActorId target)const{return queries_.can_attack(source,target);}
    bool request_ability(const AbilityRequest& request);
    bool submit_ability(const ActorCommand& command){const auto request=decode_ability_request(command);return request&&request_ability(*request);}
    AbilityExecution execution(const ActorRuntime& actor)const noexcept{return queries_.execution(actor);}
    AbilityOptions ability_options(const ActorRuntime& actor,uint64_t preview_item=0)const{return queries_.ability_options(actor,preview_item);}
    double threat_range(const ActorRuntime& actor)const noexcept{return queries_.threat_range(actor);}
    AbilityTick advance_weapon(ActorRuntime& actor,double dt,bool approaching){return abilities_.advance_weapon(actor,dt,approaching);}
    void finish_ability(ActorRuntime& actor){return abilities_.finish_ability(actor);}
    bool advance_innate(ActorRuntime& actor,double dt){return abilities_.advance_innate(actor,dt);}
    void finish_contact(ActorRuntime& actor,bool obstructed=false){return abilities_.finish_contact(actor,obstructed);}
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
    void apply_guard_stun(ActorRuntime& actor,double duration);
    ActionContext ctx_;
    ActionQueries queries_{ctx_};
    AbilityActions abilities_{ctx_,queries_};
    LocomotionActions locomotion_{ctx_,queries_,abilities_};
    EquipmentActions equipment_{ctx_,queries_,abilities_};
};
}
