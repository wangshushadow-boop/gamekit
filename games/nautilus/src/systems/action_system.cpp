#include "nautilus/nautilus_game.hpp"
#include <algorithm>
namespace nautilus {
// 角色状态来自现有权威数据及当前动作组，不保存会过期的标签副本。
gamekit::action::Tags Game::actor_tags(const ActorRuntime& actor) const noexcept{
    StateContext context;
    if(actor.id==player_actor().id){
        const auto main=inventory_system_.worn(0);
        context.armed=main!=0;
        context.guard_capable=weapon_system_.profile(inventory_system_.worn(1)).guard;
        context.projectile_capable=has_projectile(main);
        const auto elapsed=dodge_elapsed();
        context.dodge_invulnerable=elapsed>=0&&elapsed<dodge_invulnerability();
        const auto* action=combat_state().attack_definition_;
        const bool aiming=context.projectile_capable&&(player_state().flags_&NAUTILUS_INPUT_BOW_AIM);
        context.movement_restricted=actor.status.staggered()||
            (attack_remaining()>0&&combat_state().melee_step_m_<=0&&!aiming&&(!action||action->movement_scale<=0));
    }
    return actor.state.view(actor,context).tags();
}
gamekit::action::Tags Game::action_tags() const noexcept{return actor_tags(player_actor());}
ActionRule Game::attack_rule(const AttackDefinition& definition,bool preparing) const noexcept{
    auto rule=preparing?action_policies_.charge:action_policies_.attack;
    rule.required_tags|=definition.required_tags;
    rule.blocked_tags|=definition.blocked_tags;
    // 蓄力不提前获得正式攻击授予的无敌或霸体。
    if(!preparing)rule.granted_tags|=definition.granted_tags;
    return rule;
}
void Game::clear_actor_actions(ActorRuntime& actor){
    if(actor.id==player_actor().id){
        desired_gear_=0;
        cancel_attack();
        player_state().actions_.clear();
        player_state().jump_charge_s_=0;
        player_state().walk_forward_.reset();
    }
    actor.state.reset();
}
void Game::apply_guard_stun(double duration){
    auto& actor=player_actor();
    if(actor_tags(actor)&nautilus::action_tags::super_armor)return;
    actor.status.guard_stun=std::max(0.,duration);
    if(actor.status.guard_stun>0&&status_rules_.guard_stun_interrupts)
        clear_actor_actions(actor);
}
}
