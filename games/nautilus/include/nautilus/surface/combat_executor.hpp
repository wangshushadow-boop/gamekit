#pragma once
#include "nautilus/entities.hpp"
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/combat_system.hpp"
#include "nautilus/systems/movement_system.hpp"
#include "nautilus/systems/combat_geometry.hpp"
namespace nautilus {
struct ActorWorldQuery;
struct ActorEffectPort;
// 星球地表专用的接触检测、投射物与动作采样。结算和去重由 CombatSystem 持有。
struct CombatEffects {
    void* user;
    void (*respawn)(void*,size_t);
    void (*prepare_npc)(void*,ActorId,ActorId);
    void (*say)(void*,uint32_t);
    bool (*can_gather)(void*,const ActorRuntime&,const nautilus_resource&);
    void (*collect)(void*,const ActorRuntime&,size_t);
};
class SurfaceCombatExecutor {
public:
    SurfaceCombatExecutor(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        const InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        SpatialSystem& spatial,MovementSystem& movement,ActionSystem& actions,CombatSystem& rules,
        const Planet& planet,const std::vector<nautilus_resource>& resources,
        const std::vector<nautilus_scenery>& scenery,const std::vector<nautilus_building>& buildings,
        const uint64_t& universe_tick,CombatEffects effects,SceneEntities entities)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),weapon_system_(weapons),
        ability_system_(abilities),spatial_system_(spatial),movement_system_(movement),action_system_(actions),
        combat_system_(rules),planet_(planet),resources_(resources),scenery_(scenery),buildings_(buildings),
        universe_tick_(universe_tick),effects_(effects),entities_(std::move(entities)){}
    SurfaceCombatExecutor(const SurfaceCombatExecutor&)=delete;
    SurfaceCombatExecutor& operator=(const SurfaceCombatExecutor&)=delete;
    ~SurfaceCombatExecutor(){for(const auto& a:arrows_)retire_projectile(a.flight.id);}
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
    // 所有角色通过共享模拟消费世界查询和效果端口；地表层不推进动作或运动。
    ActorWorldQuery world_query() const noexcept;
    ActorEffectPort effect_port() noexcept;
    void advance_arrows(double dt);
    size_t arrow_count()const noexcept{return arrows_.size();}
    void retire_actor(ActorId source)noexcept;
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
    ArrowContact trace_arrow(ActorId source,Vec3 origin,Vec3 direction,double length,bool include_shields=true) const;
    bool commit_contact(ActorRuntime& source,ActorId target);
    bool resolve_hit(size_t from,size_t to,const Vec3* contact=nullptr,const Arrow* arrow=nullptr,const Vec3* shield_contact=nullptr,bool shield_tested=false);
    Vec3 ground(const ActorRuntime& actor)const noexcept;
    Capsule hurt_body(const ActorRuntime& actor)const noexcept;
    SocketFrame sample_socket(const ActorRuntime& actor,uint32_t gear,uint32_t socket,std::string_view clip,double phase,uint64_t serial)const;
    bool guard_available(const ActorRuntime& actor,Vec3 incoming)const;
    std::optional<std::pair<SocketFrame,ShieldProfile>> guard_shape(const ActorRuntime& actor,Vec3 incoming)const;
    void sampled_sweep(ActorRuntime& actor,double previous_s,double elapsed_s);
    std::optional<MotionTarget> motion_target(const ActorRuntime& source,ActorId target)const;
    void loose_arrow(const ActorRuntime& source,const AbilityTick::Projectile& launch);
    void execute_active(ActorRuntime& actor,const AbilityTick& tick);
    double distance(Vec3 a,Vec3 b)const noexcept{return spatial_system_.distance(a,b);}
    bool visible(Vec3 a,Vec3 b)const noexcept{return spatial_system_.visible(a,b);}
    const InnateAbility* innate_ability(uint32_t kind)const noexcept{return ability_system_.resolve(kind,0,false).innate;}
    const Config& config_;
    ActorRegistry& actors_;
    gamekit::character::CharacterManager& characters_;
    const InventorySystem& inventory_system_;
    const WeaponSystem& weapon_system_;
    const AbilitySystem& ability_system_;
    SpatialSystem& spatial_system_;
    MovementSystem& movement_system_;
    ActionSystem& action_system_;
    CombatSystem& combat_system_;
    const Planet& planet_;
    const std::vector<nautilus_resource>& resources_;
    const std::vector<nautilus_scenery>& scenery_;
    const std::vector<nautilus_building>& buildings_;
    const uint64_t& universe_tick_;
    CombatEffects effects_;
    struct BladeHistory {uint64_t serial=0;double elapsed=-1;std::array<Vec3,2> blade{};};
    std::map<ActorId,BladeHistory> blade_history_;
    std::vector<Arrow> arrows_;
    bool advancing_arrows_=false;
    void retire_projectile(EntityId id);
    SceneEntities entities_;
    CombatGeometry geometry_;
    nautilus_pose_sampler pose_sampler_=nullptr;
    void* pose_user_=nullptr;
};
}
