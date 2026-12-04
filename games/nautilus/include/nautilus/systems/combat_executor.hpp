#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
namespace nautilus {
// 跨系统命中副作用由组合根接线；战斗执行只依赖角色、武器及空间等显式接口。
struct CombatEffects {
    void* user;
    void (*respawn)(void*,size_t);
    void (*prepare_npc)(void*,ActorId,ActorId);
    void (*say)(void*,uint32_t);
    bool (*can_gather)(void*,const nautilus_resource&);
    void (*collect)(void*,size_t);
};
class CombatExecutor {
public:
    CombatExecutor(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        const InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        const SpatialSystem& spatial,MovementSystem& movement,ActionSystem& actions,CombatSystem& rules,
        const Planet& planet,const std::vector<nautilus_resource>& resources,
        const std::vector<nautilus_scenery>& scenery,const std::vector<nautilus_building>& buildings,
        const uint64_t& universe_tick,CombatEffects effects)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),weapon_system_(weapons),
        ability_system_(abilities),spatial_system_(spatial),movement_system_(movement),action_system_(actions),
        combat_system_(rules),planet_(planet),resources_(resources),scenery_(scenery),buildings_(buildings),
        universe_tick_(universe_tick),effects_(effects){}
    void load_geometry(const std::filesystem::path& root);
    void validate_pose_sampler()const{validate_pose_sampler(ability_system_);}
    void validate_pose_sampler(const AbilitySystem& abilities)const;
    void validate_weapon_profiles(const WeaponSystem& weapons,const AbilitySystem& abilities)const;
    const CombatGeometry& geometry()const noexcept{return geometry_;}
    Vec3 ground_position(const ActorRuntime& a)const noexcept{return ground(a);}
    Capsule body_shape(const ActorRuntime& a)const noexcept{return hurt_body(a);}
    void set_pose_sampler(nautilus_pose_sampler provider,void* user)noexcept{pose_sampler_=provider;pose_user_=user;}
    void set_weapon_sweep(nautilus_weapon_sweep provider,void* user)noexcept{weapon_sweep_=provider;sweep_user_=user;}
    void set_shield_query(nautilus_shield_query provider,void* user)noexcept{shield_query_=provider;shield_user_=user;}
    void select_melee_target(uint64_t locked_id){select_melee_target(actors_.player().id,locked_id);}
    void select_melee_target(ActorId source,ActorId locked_id);
    void loose_arrow(ActorId source,double charge);
    void update_weapon_attack(ActorRuntime& actor,double dt,double speed);
    void finish_weapon_attack(ActorRuntime& actor,bool pending_weapon=false);
    bool update_npc_weapon(ActorRuntime& actor,double dt);
    double npc_weapon_range(const ActorRuntime& actor)const noexcept;
    bool advance_innate(ActorRuntime& actor,double dt);
    void advance_arrows(double dt);
    void update_player_attack(double dt,double speed);
    void finish_player_attack(bool pending_weapon);
    size_t arrow_count()const noexcept{return arrows_.size();}
    void clear_arrows()noexcept{arrows_.clear();}
    void remove_arrows(ActorId source)noexcept;
    void read_arrows(std::span<nautilus_arrow> out)const;
private:
    struct Arrow {
        nautilus_arrow flight;
        ActorId source;
        double speed,remaining,damage_scale,impact_scale;
        float attack;
        uint64_t attack_serial;
        uint32_t gear=0; // 发射时的装备语义，换装后不改变
        double embedded_s=0,embedded_duration_s=0; // 发射时捕获，避免调参改变在途投射物
    };
    struct ArrowContact {double distance;size_t actor;bool hit;bool shield=false;};
    ArrowContact trace_arrow(ActorId source,Vec3 origin,Vec3 direction,double length) const;
    bool hit_actor(ActorId source,ActorId target);
    bool resolve_hit(size_t from,size_t to,const Vec3* contact=nullptr,const Arrow* arrow=nullptr,const Vec3* shield_contact=nullptr,bool shield_tested=false);
    Vec3 ground(const ActorRuntime& actor)const noexcept;
    Capsule hurt_body(const ActorRuntime& actor)const noexcept;
    SocketFrame sample_socket(const ActorRuntime& actor,uint32_t gear,uint32_t socket,std::string_view clip,double phase,uint64_t serial)const;
    bool guard_available(const ActorRuntime& actor,Vec3 incoming)const;
    std::optional<std::pair<SocketFrame,ShieldProfile>> guard_shape(const ActorRuntime& actor,Vec3 incoming)const;
    void sampled_sweep(ActorRuntime& actor,double previous_s,double elapsed_s);
    void strike(ActorRuntime& actor);
    void sweep_attack(ActorRuntime& actor,double previous_s,double elapsed_s);
    ActorRuntime& player_actor()noexcept{return actors_.player();}
    const ActorRuntime& player_actor()const noexcept{return actors_.player();}
    PlayerState& player_state()noexcept{return *player_actor().control;}
    CombatState& combat_state()noexcept{return *player_actor().combat;}
    const CombatState& combat_state()const noexcept{return *player_actor().combat;}
    double distance(Vec3 a,Vec3 b)const noexcept{return spatial_system_.distance(a,b);}
    bool visible(Vec3 a,Vec3 b)const noexcept{return spatial_system_.visible(a,b);}
    const InnateAbility* innate_ability(uint32_t kind)const noexcept{return ability_system_.resolve(kind,0,false).innate;}
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const InventorySystem& inventory_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    const SpatialSystem& spatial_system_;
    MovementSystem& movement_system_;
    ActionSystem& action_system_;
    CombatSystem& combat_system_;
    const Planet& planet_;
    const std::vector<nautilus_resource>& resources_;
    const std::vector<nautilus_scenery>& scenery_;
    const std::vector<nautilus_building>& buildings_;
    const uint64_t& universe_tick_;
    CombatEffects effects_;
    std::vector<Arrow> arrows_;
    bool advancing_arrows_=false;
    uint64_t next_arrow_id_=1;
    CombatGeometry geometry_;
    nautilus_pose_sampler pose_sampler_=nullptr;
    void* pose_user_=nullptr;
    nautilus_weapon_sweep weapon_sweep_=nullptr;
    void* sweep_user_=nullptr;
    nautilus_shield_query shield_query_=nullptr;
    void* shield_user_=nullptr;
    std::vector<nautilus_sweep_candidate> sweep_candidates_;
    std::vector<nautilus_sweep_contact> sweep_contacts_;
};
}
