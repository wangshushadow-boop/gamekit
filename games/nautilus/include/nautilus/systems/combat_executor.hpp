#pragma once
#include "nautilus/systems/action_system.hpp"
#include "nautilus/systems/movement_system.hpp"
namespace nautilus {
// 跨系统命中副作用由组合根接线；战斗执行只依赖角色、武器及空间等显式接口。
struct CombatEffects {
    void* user;
    void (*respawn)(void*,size_t);
    void (*prepare_npc)(void*,size_t,size_t);
    void (*say)(void*,uint32_t);
    bool (*can_gather)(void*,const nautilus_resource&);
    void (*collect)(void*,nautilus_resource&);
};
class CombatExecutor {
public:
    CombatExecutor(const Config& config,ActorRegistry& actors,gamekit::character::CharacterManager& characters,
        const InventorySystem& inventory,const WeaponSystem& weapons,const AbilitySystem& abilities,
        const SpatialSystem& spatial,MovementSystem& movement,ActionSystem& actions,CombatSystem& rules,
        const Planet& planet,std::vector<nautilus_resource>& resources,
        const std::vector<nautilus_scenery>& scenery,const std::vector<nautilus_building>& buildings,
        const uint64_t& universe_tick,CombatEffects effects)
        :config_(config),actors_(actors),characters_(characters),inventory_system_(inventory),weapon_system_(weapons),
        ability_system_(abilities),spatial_system_(spatial),movement_system_(movement),action_system_(actions),
        combat_system_(rules),planet_(planet),resources_(resources),scenery_(scenery),buildings_(buildings),
        universe_tick_(universe_tick),effects_(effects){}
    void set_weapon_sweep(nautilus_weapon_sweep provider,void* user)noexcept{weapon_sweep_=provider;sweep_user_=user;}
    void set_shield_query(nautilus_shield_query provider,void* user)noexcept{shield_query_=provider;shield_user_=user;}
    void select_melee_target(uint64_t locked_id);
    void loose_arrow(double charge);
    void advance_arrows(double dt);
    void update_player_attack(double dt,double speed);
    void finish_player_attack(bool pending_weapon);
    bool hit(size_t from,size_t to){return resolve_hit(from,to);}
    size_t arrow_count()const noexcept{return arrows_.size();}
    void clear_arrows()noexcept{arrows_.clear();}
    void read_arrows(std::span<nautilus_arrow> out)const;
private:
    struct Arrow {
        nautilus_arrow flight;
        double speed,remaining,damage_scale,impact_scale;
        float attack;
        uint64_t attack_serial;
        uint32_t gear=0; // 发射时的装备语义，换装后不改变
        double embedded_s=0;
    };
    struct ArrowContact {double distance;size_t actor;bool hit;};
    ArrowContact trace_arrow(Vec3 origin,Vec3 direction,double length) const;
    bool resolve_hit(size_t from,size_t to,const Vec3* contact=nullptr,const Arrow* arrow=nullptr);
    void strike();
    void sweep_attack(double previous_s,double elapsed_s);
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
    std::vector<nautilus_resource>& resources_;
    const std::vector<nautilus_scenery>& scenery_;
    const std::vector<nautilus_building>& buildings_;
    const uint64_t& universe_tick_;
    CombatEffects effects_;
    std::vector<Arrow> arrows_;
    uint64_t next_arrow_id_=1;
    nautilus_weapon_sweep weapon_sweep_=nullptr;
    void* sweep_user_=nullptr;
    nautilus_shield_query shield_query_=nullptr;
    void* shield_user_=nullptr;
    std::vector<nautilus_sweep_candidate> sweep_candidates_;
    std::vector<nautilus_sweep_contact> sweep_contacts_;
};
}
