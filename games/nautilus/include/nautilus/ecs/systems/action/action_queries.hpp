#pragma once
#include "gamekit/action/cancel_window.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/systems/action/action_context.hpp"

namespace nautilus {
// 只读查询与准入规则组合；所有标签、能力视图和快照从同一角色状态推导。
class ActionQueries {
public:
    explicit ActionQueries(const ActionContext& ctx):ctx_(ctx){}
    double dodge_elapsed(const ActorRuntime& actor) const noexcept;
    bool buffered_dodge(const ActorRuntime& actor) const noexcept;
    using CancelWindows=std::array<gamekit::action::CancelWindow,3>;
    CancelWindows cancel_windows(const AttackDefinition& definition,double duration,double windup) const noexcept;
    static uint32_t prepare_cancellations(bool approaching) noexcept {
        return NAUTILUS_CANCEL_DODGE|NAUTILUS_CANCEL_GUARD|(approaching?NAUTILUS_CANCEL_MOVE:0);
    }
    uint32_t attack_cancel_mask(const ActorRuntime& actor) const noexcept;
    bool can_cancel_attack(const ActorRuntime& actor, uint32_t action) const noexcept;
    bool preparing_attack(const ActorRuntime& actor) const noexcept;
    double preparation_fraction(const ActorRuntime& actor) const noexcept;
    struct PreparedAttack { const AttackDefinition* definition;uint32_t combo; };
    PreparedAttack release_attack(const ActorRuntime& actor,double hold) const;
    uint32_t actor_action_mode(const ActorRuntime& actor) const noexcept;
    double dodge_duration(const ActorRuntime& actor) const noexcept;
    double dodge_invulnerability(const ActorRuntime& actor) const noexcept;
    nautilus_attack_state attack_state(const ActorRuntime& actor)const noexcept;
    double switch_phase(const ActorRuntime& actor)const noexcept{return switching(actor)?actor.action.state.equipment().progress():-1.;}
    const ActionPolicies& policies()const noexcept{return ctx_.action_policies_;}
    const StatusRules& status_rules()const noexcept{return ctx_.status_rules_;}
    bool buffered_attack(const ActorRuntime& actor)const noexcept;
    std::optional<bool> attack_permission(ActorId source,ActorId target)const;
    ActionRequestResult target_admission(ActorId source,ActorId target)const;
    bool can_attack(ActorId source,ActorId target)const{return attack_permission(source,target).value_or(false);}
    AbilityExecution execution(const ActorRuntime& actor)const noexcept;
    AbilityOptions ability_options(const ActorRuntime& actor,uint64_t preview_item=0)const;
    double threat_range(const ActorRuntime& actor)const noexcept;
    bool guard_active(const ActorRuntime& actor)const noexcept;
    bool perfect_guard(const ActorRuntime& actor)const noexcept;
    bool aim_active(const ActorRuntime& actor)const noexcept{return actor.combat&&actor.combat->sustained.kind==AbilityKind::aim;}
    double attack_remaining(const ActorRuntime& actor)const noexcept;
    double attack_range(const ActorRuntime& actor)const noexcept;
    std::optional<size_t> melee_target_index(const ActorRuntime& actor)const noexcept;
    bool any_attack_active()const noexcept;
    uint32_t worn(const ActorRuntime& actor,uint32_t slot)const noexcept{return ctx_.access_.worn_gear(actor.id,slot);}
    const AttackDefinition* entry_attack(const ActorRuntime& actor,bool heavy,InputChannel channel=InputChannel::primary)const noexcept;
    const AttackDefinition* entry_attack(const ActorRuntime& actor,uint32_t gear,bool heavy) const noexcept;
    ResolvedBinding binding_for(const ActorRuntime& actor,uint32_t main,uint32_t off,InputChannel channel)const noexcept{
        const auto result=ctx_.weapon_system_.binding(main,off,channel);
        // 真实装备授予武器能力，未配置身体能力的战术角色空手时可用拳术。
        return result.gear==unarmed_gear&&(actor.profile.behavior.algorithm!=AIBehavior::tactical||!actor.profile.innate_ability_id.empty())?ResolvedBinding{}:result;
    }
    ResolvedBinding binding(const ActorRuntime& actor,InputChannel channel)const noexcept{return binding_for(actor,worn(actor,0),worn(actor,1),channel);}
    uint32_t attack_gear(const ActorRuntime& actor,InputChannel channel=InputChannel::primary)const noexcept{
        const auto b=binding(actor,channel);return b.kind==BindingKind::attack?b.gear:0;
    }
    InputChannel preferred_attack_channel(const ActorRuntime& actor)const noexcept{return attack_gear(actor)?InputChannel::primary:InputChannel::secondary;}
    uint32_t preferred_attack_gear(const ActorRuntime& actor)const noexcept{return attack_gear(actor,preferred_attack_channel(actor));}
    uint64_t attack_item(const ActorRuntime& actor,InputChannel channel)const noexcept{
        const auto b=binding(actor,channel);return b.kind==BindingKind::attack?ctx_.access_.worn_item(actor.id,b.slot):0;
    }
    ResolvedBinding guard_binding(const ActorRuntime& actor,bool requested_only=false)const noexcept;
    uint32_t guard_gear(const ActorRuntime& actor)const noexcept{return guard_binding(actor).gear;}
    uint64_t guard_item(const ActorRuntime& actor)const noexcept{
        const auto b=guard_binding(actor,true);return b.gear?ctx_.access_.worn_item(actor.id,b.slot):0;
    }
    bool guard_requested(const ActorRuntime& actor)const noexcept{return guard_binding(actor,true).gear!=0;}
    uint32_t guard_flag(const ActorRuntime& actor)const noexcept{
        for(auto channel:{InputChannel::primary,InputChannel::secondary})if(binding(actor,channel).kind==BindingKind::guard)return input_flag(channel);
        return 0;
    }
    bool aim_requested(const ActorRuntime& actor)const noexcept;
    uint32_t movement_attack_gear(const ActorRuntime& actor)const noexcept{
        return actor.combat&&attack_remaining(actor)>0?actor.combat->attack_gear_:preferred_attack_gear(actor);
    }
    bool has_projectile(uint32_t gear) const noexcept{return ctx_.weapon_system_.projectile(gear);}
    double projectile_draw(uint32_t gear) const noexcept{return ctx_.weapon_system_.draw_time(gear);}
    gamekit::action::Tags actor_tags(const ActorRuntime& actor) const noexcept;
    double distance(Vec3 a,Vec3 b)const noexcept{return ctx_.spatial_.distance(a,b);}
    bool switching(const ActorRuntime& actor)const noexcept{return actor.action.state.equipment().id()==NAUTILUS_QUICKSLOT_1;}
    double preparation_hold(const ActorRuntime& actor)const noexcept{
        const auto& c=*actor.combat;return c.attack_release_pending_?c.attack_released_hold_s_:c.attack_hold_s_;
    }
    const AttackDefinition* combo_successor(ActorRuntime& actor,InputChannel channel,uint32_t gear,uint64_t item)const;
    gamekit::ability::AbilitySet& abilities(ActorRuntime& actor)const;
    static uint64_t attack_source(uint32_t gear,uint64_t item)noexcept{
        return gear==unarmed_gear?unarmed_source:item;
    }
    ActionRule attack_rule(const AttackDefinition& definition,bool preparing=false)const noexcept;
private:
    std::array<AttackSource,2> sources(const std::array<ResolvedBinding,2>& bindings,
        const std::array<uint64_t,2>& items) const noexcept;
    ActorAbilities& bound(const ActorRuntime& actor,const std::array<AttackSource,2>& attacks)const;
    const ActionContext& ctx_;
};
}
