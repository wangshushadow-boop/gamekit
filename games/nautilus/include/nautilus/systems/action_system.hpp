#pragma once
#include "nautilus/systems/spatial_system.hpp"
#include "nautilus/systems/inventory_system.hpp"
#include "nautilus/systems/weapon_system.hpp"
#include "nautilus/systems/combat_system.hpp"
namespace nautilus {
// 跨域副作用端口：动作系统不能直接调用 Game，也不能访问世界容器。
struct ActionEffects {
    void* user;
    void (*select_melee_target)(void*,ActorId,ActorId);
    void (*loose_arrow)(void*,ActorId,double);
    void (*world_command)(void*,const ActorCommand&);
    void (*say)(void*,uint32_t);
    void (*clear_weapon_request)(void*);
};
class ActionSystem {
public:
    ActionSystem(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        const InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        const SpatialSystem& spatial,const CombatSystem& combat_rules,ActionPolicies policies,StatusRules status,ActionEffects effects)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),weapon_system_(weapons),
        ability_system_(abilities),spatial_(spatial),combat_rules_(combat_rules),action_policies_(policies),status_rules_(status),effects_(effects){}
    const ActionPolicies& policies()const noexcept{return action_policies_;}
    const StatusRules& status_rules()const noexcept{return status_rules_;}
    void process_action_requests(double dt);
    void tick_player_status(double dt) noexcept;
    void pause();
    void update_attack_prepare(double dt,bool approaching);
    void cancel_attack() noexcept;
    void clear_attack_input() noexcept;
    void clear_attack_buffer() noexcept;
    void consume_buffered_attack(){consume_buffered_attack(player_actor());}
    void consume_buffered_attack(ActorRuntime& actor);
    bool begin_attack_prepare(uint64_t locked_id,bool chain=false);
    bool preparing_attack() const noexcept;
    bool buffered_attack() const noexcept{return buffered_attack(player_actor());}
    bool buffered_attack(const ActorRuntime& actor)const noexcept;
    bool buffered_dodge() const noexcept;
    bool spend_stamina(double amount){return spend_stamina(player_actor(),amount);}
    bool spend_stamina(ActorRuntime& actor,double amount);
    bool can_attack(ActorId source,ActorId target)const;
    bool request_attack(const ActorCommand& command);
    bool start_innate(const ActorCommand& command);
    bool start_weapon_attack(ActorRuntime& actor,const AttackDefinition& definition,ActorId target,uint32_t combo,bool prepared=false,double prefix=0.);
    double attack_remaining(const ActorRuntime& actor)const noexcept;
    double attack_range(const ActorRuntime& actor)const noexcept;
    std::optional<size_t> melee_target_index(const ActorRuntime& actor)const noexcept;
    void cancel_attack(ActorRuntime& actor)noexcept;
    void apply_guard_stun(ActorRuntime& actor,double duration);
    bool any_attack_active()const noexcept;
    void clear_definition_references()noexcept;
    uint32_t worn(const ActorRuntime& actor,uint32_t slot)const noexcept{return inventory_system_.worn_for(actor.id,slot);}
    const AttackDefinition* entry_attack(const ActorRuntime& actor,bool heavy)const noexcept;
    double attack_remaining() const noexcept;
    double dodge_elapsed() const noexcept;
    double dodge_duration() const noexcept;
    double dodge_progress(double elapsed) const noexcept;
    double attack_range() const noexcept;
    const AttackDefinition* entry_attack(uint32_t gear,bool heavy) const noexcept;
    bool has_projectile(uint32_t gear) const noexcept{return weapon_system_.projectile(gear,ability_system_);}
    double projectile_draw(uint32_t gear) const noexcept{return weapon_system_.draw_time(gear,config_);}
    gamekit::action::Tags action_tags() const noexcept;
    gamekit::action::Tags actor_tags(const ActorRuntime& actor) const noexcept;
    void clear_actor_actions(ActorRuntime& actor);
    void apply_guard_stun(double duration){apply_guard_stun(player_actor(),duration);}
    nautilus_attack_state attack_state() const noexcept;
    std::optional<size_t> melee_target_index()const noexcept{
        const auto id=combat_state().melee_target_;return id?actors_.index_of(*id):std::nullopt;
    }
private:
    ActorRuntime& player_actor() noexcept{return actors_.player();}
    const ActorRuntime& player_actor()const noexcept{return actors_.player();}
    PlayerState& player_state()noexcept{return *player_actor().control;}
    const PlayerState& player_state()const noexcept{return *player_actor().control;}
    CombatState& combat_state()noexcept{return *player_actor().combat;}
    const CombatState& combat_state()const noexcept{return *player_actor().combat;}
    double distance(Vec3 a,Vec3 b)const noexcept{return spatial_.distance(a,b);}
    bool visible(Vec3 a,Vec3 b)const noexcept{return spatial_.visible(a,b);}
    bool switching()const noexcept{return player_actor().state.equipment().timeline.id()==NAUTILUS_QUICKSLOT_1;}
    double preparation_hold()const noexcept{
        const auto& c=combat_state();return c.attack_release_pending_?c.attack_released_hold_s_:c.attack_hold_s_;
    }
    const AttackDefinition* next_attack(const AttackDefinition& action)const noexcept{return ability_system_.next(action);}
    bool owns_action(uint32_t gear,const AttackDefinition& action)const noexcept{return weapon_system_.profile(gear).moveset_index==action.moveset_index;}
    void begin_combat_debug() noexcept;
    bool start_attack(const AttackDefinition& d,uint64_t target,uint32_t combo,bool prepared=false,double prefix=0.){return start_weapon_attack(player_actor(),d,target,combo,prepared,prefix);}
    void attack_press(uint64_t locked_id);
    void attack_release();
    double preparation_fraction() const noexcept;
    void primary_action(uint64_t locked_id,bool heavy=false);
    uint32_t attack_cancel_mask()const noexcept;
    bool can_cancel_attack(uint32_t action)const noexcept;
    uint32_t player_action_mode()const noexcept;
    double dodge_invulnerability()const noexcept;
    void jump();
    void press_jump();
    bool dodge(uint32_t kind,std::optional<Vec3> direction={});
    ActionRule attack_rule(const AttackDefinition& definition,bool preparing=false)const noexcept;
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const InventorySystem& inventory_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    const SpatialSystem& spatial_;
    const CombatSystem& combat_rules_;
    ActionPolicies action_policies_;
    StatusRules status_rules_;
    ActionEffects effects_;
};
}
