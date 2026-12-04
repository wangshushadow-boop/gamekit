#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/systems/weapon_system.hpp"
#include "nautilus/systems/combat_system.hpp"
namespace nautilus {
// 跨域副作用端口：动作系统不能直接调用 Game，也不能访问世界容器。
struct ActionEffects {
    void* user;
    void (*execute)(void*,const AbilityEffect&); // 统一跨域效果请求
    void (*world_command)(void*,const ActorCommand&);
    void (*say)(void*,uint32_t);
    void (*clear_weapon_request)(void*);
};
class ActionSystem {
public:
    ActionSystem(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        const SpatialSystem& spatial,const CombatSystem& combat_rules,ActionPolicies policies,StatusRules status,ActionEffects effects)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),weapon_system_(weapons),
        ability_system_(abilities),spatial_(spatial),combat_rules_(combat_rules),action_policies_(policies),status_rules_(status),effects_(effects){}
    double dodge_elapsed(const ActorRuntime& actor) const noexcept;
    bool buffered_dodge(const ActorRuntime& actor) const noexcept;
    void clear_attack_buffer(ActorRuntime& actor) noexcept;
    uint32_t attack_cancel_mask(const ActorRuntime& actor) const noexcept;
    bool can_cancel_attack(const ActorRuntime& actor, uint32_t action) const noexcept;
    void begin_combat_debug(ActorRuntime& actor) noexcept;
    void cancel_attack(ActorRuntime& actor) noexcept;
    bool preparing_attack(const ActorRuntime& actor) const noexcept;
    void clear_attack_input(ActorRuntime& actor) noexcept;
    bool begin_attack_prepare(ActorRuntime& actor, uint64_t locked_id,bool chain=false);
    bool attack_press(ActorRuntime& actor, uint64_t locked_id,InputChannel channel=InputChannel::primary);
    bool attack_release(ActorRuntime& actor,InputChannel channel=InputChannel::primary);
    double preparation_fraction(const ActorRuntime& actor) const noexcept;
    void update_attack_prepare(ActorRuntime& actor, double dt,bool approaching);
    bool primary_action(ActorRuntime& actor, uint64_t locked_id,bool heavy=false,InputChannel channel=InputChannel::primary);
    uint32_t player_action_mode(const ActorRuntime& actor) const noexcept;
    void press_jump(ActorRuntime& actor);
    void jump(ActorRuntime& actor);
    double dodge_duration(const ActorRuntime& actor) const noexcept;
    double dodge_invulnerability(const ActorRuntime& actor) const noexcept;
    bool dodge(ActorRuntime& actor, uint32_t kind,std::optional<Vec3> direction);
    double dodge_progress(const ActorRuntime& actor, double elapsed) const noexcept;
    void process_action_requests(ActorRuntime& actor, double dt);
    nautilus_attack_state attack_state(const ActorRuntime& actor)const noexcept;
    void tick_actor_status(ActorRuntime& actor,double dt) noexcept;
    bool request_switch(ActorRuntime& actor,uint64_t item);
    void update_switch(ActorRuntime& actor,double dt);
    double switch_phase(const ActorRuntime& actor)const noexcept{return switching(actor)?actor.state.equipment().timeline.progress():-1.;}
    const ActionPolicies& policies()const noexcept{return action_policies_;}
    const StatusRules& status_rules()const noexcept{return status_rules_;}
    void process_action_requests(double dt){process_action_requests(player_actor(),dt);}
    void tick_player_status(double dt) noexcept{tick_actor_status(player_actor(),dt);}
    void pause();
    void update_attack_prepare(double dt,bool approaching){update_attack_prepare(player_actor(),dt,approaching);}
    void cancel_attack() noexcept{cancel_attack(player_actor());}
    void clear_attack_input() noexcept{clear_attack_input(player_actor());}
    void clear_attack_buffer() noexcept{clear_attack_buffer(player_actor());}
    void consume_buffered_attack(){consume_buffered_attack(player_actor());}
    void consume_buffered_attack(ActorRuntime& actor);
    bool begin_attack_prepare(uint64_t locked_id,bool chain=false){return begin_attack_prepare(player_actor(),locked_id,chain);}
    bool preparing_attack() const noexcept{return preparing_attack(player_actor());}
    bool buffered_attack() const noexcept{return buffered_attack(player_actor());}
    bool buffered_attack(const ActorRuntime& actor)const noexcept;
    bool buffered_dodge() const noexcept{return buffered_dodge(player_actor());}
    bool spend_stamina(double amount){return spend_stamina(player_actor(),amount);}
    bool spend_stamina(ActorRuntime& actor,double amount);
    bool can_attack(ActorId source,ActorId target)const;
    bool request_ability(const AbilityRequest& request);
    bool submit_ability(const ActorCommand& command){const auto request=decode_ability_request(command);return request&&request_ability(*request);}
    AbilityExecution execution(const ActorRuntime& actor)const noexcept;
    AbilityOptions ability_options(const ActorRuntime& actor,uint64_t preview_item=0)const;
    double threat_range(const ActorRuntime& actor)const noexcept;
    AbilityTick advance_weapon(ActorRuntime& actor,double dt,bool approaching);
    void finish_ability(ActorRuntime& actor);
    bool advance_innate(ActorRuntime& actor,double dt);
    void finish_contact(ActorRuntime& actor,bool obstructed=false);
    void interrupt_innate(ActorRuntime& actor,double duration);
    AbilityKind update_sustained(ActorRuntime& actor,double dt);
    void stop_sustained(ActorRuntime& actor)noexcept;
    bool guard_active(const ActorRuntime& actor)const noexcept;
    bool perfect_guard(const ActorRuntime& actor)const noexcept;
    void consume_guard(ActorRuntime& actor,bool perfect,double impact_scale);
    bool aim_active(const ActorRuntime& actor)const noexcept{return actor.combat&&actor.combat->sustained.kind==AbilityKind::aim;}
    bool start_weapon_attack(ActorRuntime& actor,const AttackDefinition& definition,ActorId target,uint32_t combo,bool prepared=false,double prefix=0.,InputChannel channel=InputChannel::primary);
    double attack_remaining(const ActorRuntime& actor)const noexcept;
    double attack_range(const ActorRuntime& actor)const noexcept;
    std::optional<size_t> melee_target_index(const ActorRuntime& actor)const noexcept;
    void apply_guard_stun(ActorRuntime& actor,double duration);
    bool any_attack_active()const noexcept;
    void clear_definition_references()noexcept;
    uint32_t worn(const ActorRuntime& actor,uint32_t slot)const noexcept{return inventory_system_.worn_for(actor.id,slot);}
    const AttackDefinition* entry_attack(const ActorRuntime& actor,bool heavy,InputChannel channel=InputChannel::primary)const noexcept;
    double attack_remaining() const noexcept;
    double dodge_elapsed() const noexcept{return dodge_elapsed(player_actor());}
    double dodge_duration() const noexcept{return dodge_duration(player_actor());}
    double dodge_progress(double elapsed) const noexcept{return dodge_progress(player_actor(),elapsed);}
    double attack_range() const noexcept;
    const AttackDefinition* entry_attack(uint32_t gear,bool heavy) const noexcept;
    ResolvedBinding binding(const ActorRuntime& actor,InputChannel channel)const noexcept{return weapon_system_.binding(worn(actor,0),worn(actor,1),channel);}
    uint32_t attack_gear(const ActorRuntime& actor,InputChannel channel=InputChannel::primary)const noexcept{
        const auto b=binding(actor,channel);return b.kind==BindingKind::attack?b.gear:0;
    }
    InputChannel preferred_attack_channel(const ActorRuntime& actor)const noexcept{return attack_gear(actor)?InputChannel::primary:InputChannel::secondary;}
    uint32_t preferred_attack_gear(const ActorRuntime& actor)const noexcept{return attack_gear(actor,preferred_attack_channel(actor));}
    uint64_t attack_item(const ActorRuntime& actor,InputChannel channel)const noexcept{
        const auto b=binding(actor,channel);return b.kind==BindingKind::attack?inventory_system_.worn_item_for(actor.id,b.slot):0;
    }
    // 两个通道共用同一姿态和战斗状态；同时请求格挡时主通道优先。
    ResolvedBinding guard_binding(const ActorRuntime& actor,bool requested_only=false)const noexcept;
    uint32_t guard_gear(const ActorRuntime& actor)const noexcept{return guard_binding(actor).gear;}
    uint64_t guard_item(const ActorRuntime& actor)const noexcept{
        const auto b=guard_binding(actor,true);return b.gear?inventory_system_.worn_item_for(actor.id,b.slot):0;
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
    bool has_projectile(uint32_t gear) const noexcept{return weapon_system_.projectile(gear);}
    double projectile_draw(uint32_t gear) const noexcept{return weapon_system_.draw_time(gear);}
    gamekit::action::Tags action_tags() const noexcept;
    gamekit::action::Tags actor_tags(const ActorRuntime& actor) const noexcept;
    void clear_actor_actions(ActorRuntime& actor);
    void apply_guard_stun(double duration){apply_guard_stun(player_actor(),duration);}
    nautilus_attack_state attack_state() const noexcept{return attack_state(player_actor());}
    std::optional<size_t> melee_target_index()const noexcept{
        const auto id=combat_state().melee_target_;return id?actors_.index_of(*id):std::nullopt;
    }
private:
    ActorRuntime& player_actor() noexcept{return actors_.player();}
    const ActorRuntime& player_actor()const noexcept{return actors_.player();}
    PlayerState& player_state()noexcept{return *player_actor().control;}
    const PlayerState& player_state()const noexcept{return *player_actor().control;}
    AbilityRuntime& combat_state()noexcept{return *player_actor().combat;}
    const AbilityRuntime& combat_state()const noexcept{return *player_actor().combat;}
    double distance(Vec3 a,Vec3 b)const noexcept{return spatial_.distance(a,b);}
    bool visible(Vec3 a,Vec3 b)const noexcept{return spatial_.visible(a,b);}
    bool switching()const noexcept{return switching(player_actor());}
    void start_switch(ActorRuntime& actor);
    bool switching(const ActorRuntime& actor)const noexcept{return actor.state.equipment().timeline.id()==NAUTILUS_QUICKSLOT_1;}
    double preparation_hold()const noexcept{return preparation_hold(player_actor());}
    double preparation_hold(const ActorRuntime& actor)const noexcept{
        const auto& c=*actor.combat;return c.attack_release_pending_?c.attack_released_hold_s_:c.attack_hold_s_;
    }
    const AttackDefinition* next_attack(const AttackDefinition& action)const noexcept{return ability_system_.next(action);}
    bool owns_action(uint32_t gear,const AttackDefinition& action)const noexcept{return weapon_system_.moveset_index(gear)==action.moveset_index;}
    void begin_combat_debug() noexcept{begin_combat_debug(player_actor());}
    bool start_attack(const AttackDefinition& d,uint64_t target,uint32_t combo,bool prepared=false,double prefix=0.){return start_weapon_attack(player_actor(),d,target,combo,prepared,prefix);}
    void attack_press(uint64_t locked_id){attack_press(player_actor(),locked_id);}
    void attack_release(){attack_release(player_actor());}
    double preparation_fraction() const noexcept{return preparation_fraction(player_actor());}
    void primary_action(uint64_t locked_id,bool heavy=false){primary_action(player_actor(),locked_id,heavy);}
    uint32_t attack_cancel_mask()const noexcept{return attack_cancel_mask(player_actor());}
    bool can_cancel_attack(uint32_t action)const noexcept{return can_cancel_attack(player_actor(),action);}
    uint32_t player_action_mode()const noexcept{return player_action_mode(player_actor());}
    double dodge_invulnerability()const noexcept{return dodge_invulnerability(player_actor());}
    void jump(){jump(player_actor());}
    void press_jump(){press_jump(player_actor());}
    bool dodge(uint32_t kind,std::optional<Vec3> direction={}){return dodge(player_actor(),kind,direction);}
    bool start_innate(const AbilityRequest& request);
    ActionRule attack_rule(const AttackDefinition& definition,bool preparing=false)const noexcept;
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    InventorySystem& inventory_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    const SpatialSystem& spatial_;
    const CombatSystem& combat_rules_;
    ActionPolicies action_policies_;
    StatusRules status_rules_;
    ActionEffects effects_;
};
}
