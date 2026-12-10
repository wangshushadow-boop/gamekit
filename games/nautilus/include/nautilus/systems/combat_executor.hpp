#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_system.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
namespace nautilus {
struct ActorAbilityPort;
// 跨系统命中副作用由组合根接线；战斗执行只依赖角色、武器及空间等显式接口。
struct CombatEffects {
    void* user;
    void (*respawn)(void*,size_t);
    void (*prepare_npc)(void*,ActorId,ActorId);
    void (*say)(void*,uint32_t);
    bool (*can_gather)(void*,const ActorRuntime&,const nautilus_resource&);
    void (*collect)(void*,const ActorRuntime&,size_t);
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
    void replace_geometry(CombatGeometry candidate,bool validate_only);
    void load_geometry(const std::filesystem::path& root);
    void validate_pose_sampler()const{validate_pose_sampler(ability_system_);}
    void validate_pose_sampler(const AbilitySystem& abilities)const;
    void validate_weapon_profiles(const WeaponSystem& weapons,const AbilitySystem& abilities)const{validate_weapon_profiles(weapons,abilities,geometry_);}
    void validate_weapon_profiles(const WeaponSystem& weapons,const AbilitySystem& abilities,const CombatGeometry& geometry)const;
    const CombatGeometry& geometry()const noexcept{return geometry_;}
    Vec3 ground_position(const ActorRuntime& a)const noexcept{return ground(a);}
    Capsule body_shape(const ActorRuntime& a)const noexcept{return hurt_body(a);}
    void set_pose_sampler(nautilus_pose_sampler provider,void* user)noexcept{pose_sampler_=provider;pose_user_=user;}
    // 人形角色通过共享阶段端口消费权威世界查询及效果；轻量动物保留自身能力入口。
    ActorAbilityPort simulation_port() noexcept;
    bool advance_innate(ActorRuntime& actor,double dt);
    void execute_effect(const AbilityEffect& effect);
    void advance_arrows(double dt);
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
    std::optional<size_t> find_gather_target(const ActorRuntime& actor,std::optional<uint32_t> kind,bool directional)const;
    void select_melee_target(ActorId source,ActorId locked_id);
    double elevation_delta(const ActorRuntime& source,const ActorRuntime& target)const noexcept;
    std::optional<Vec3> update_action_direction(ActorRuntime& actor,const AbilityExecution& action,Vec3 origin)const;
    Vec3 action_origin(const ActorRuntime& actor,const AbilityExecution& action)const;
    void loose_arrow(ActorId source,double charge);
    void execute_active(ActorRuntime& actor,const AbilityTick& tick);
    bool prepare_weapon_step(ActorRuntime& actor,const AbilityExecution& active,double dt,double speed);
    void commit_weapon_step(ActorRuntime& actor,const AbilityTick& tick,bool approaching);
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
};
}
