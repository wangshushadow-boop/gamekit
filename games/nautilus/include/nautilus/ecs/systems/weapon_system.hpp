#pragma once
#include "nautilus/ecs/systems/ability_system.hpp"
#include "nautilus/rules/gear_catalog.hpp"
#include <optional>
#include "nautilus/ecs/components/actor_command.hpp"
namespace YAML { class Node; }
namespace nautilus {
// 攻击与格挡分别定义；不再通过装备类别或互斥布尔字段描述能力。
// 挂点是表现几何语义，不用于决定输入通道。
// 徒手能力使用独立编号，物品实例始终为零。
inline constexpr uint32_t unarmed_gear=UINT32_MAX;
enum class CombatSocket : uint32_t { weapon=0,shield=1,projectile=2,body=3 };
struct ProjectileCapability {
    double draw_s=0,speed_mps=0,min_speed_factor=0,min_damage_factor=0,max_damage_factor=0;
    double launch_height_m=0,embedded_s=0; // 无骨架的参考发射高度、命中地面后的保留时间
    std::string geometry,prepare_animation,aim_animation;
};
struct AttackCapability {
    uint32_t moveset_index=0;
    CombatSocket socket=CombatSocket::weapon;
    float base_attack=0; // 徒手基础攻击点数，装备攻击力来自属性系统
    double range_m=0; // 唯一攻击射程；没有类别默认值或世界参数回退
    double approach_distance_m=0; // 自动接敌停步间距，载入时限制在射程内
    std::optional<ProjectileCapability> projectile;
};
struct GuardCapability {
    std::string geometry,animation; // 格挡几何与实际采样/可见动画使用同一定义
    CombatSocket socket=CombatSocket::weapon;
    double half_angle_deg=0,damage_factor=0,stamina=0,perfect_stamina=0;
};
enum class BindingKind : uint32_t { none=NAUTILUS_BIND_NONE,attack=NAUTILUS_BIND_ATTACK,guard=NAUTILUS_BIND_GUARD,aim=NAUTILUS_BIND_AIM };
struct InputBinding {BindingKind kind=BindingKind::none;uint32_t priority=0;};
struct ResolvedBinding {
    uint32_t gear=0,slot=0;
    BindingKind kind=BindingKind::none;
};
struct WeaponProfile {
    std::optional<AttackCapability> attack;
    std::optional<GuardCapability> guard;
    std::array<InputBinding,2> bindings{}; // primary/secondary，各自声明类型和竞争优先级
    std::string switch_animation; // 换装表现语义，动作时长仍由通用换装策略控制
    bool occupies_off_hand=false; // 持弓等资源占用副手时，不允许副手能力参与解析
};
// 以装备定义编号索引能力配置；不拥有物品、属性或装备状态。
class WeaponSystem {
public:
    void load(const std::filesystem::path& root,const AbilitySystem& abilities){load(root,abilities,GearCatalog::load(root));}
    void load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog);
    void load(const YAML::Node& weapons,const AbilitySystem& abilities,const GearCatalog& catalog);
    // 热更新只允许数值和动画变化；装备绑定与几何挂点变化要求重建会话。
    bool same_layout(const WeaponSystem& other)const noexcept;
    const WeaponProfile& profile(uint32_t gear) const noexcept;
    uint32_t moveset_index(uint32_t gear)const noexcept{const auto& p=profile(gear);return p.attack?p.attack->moveset_index:0;}
    bool can_guard(uint32_t gear)const noexcept{return profile(gear).guard.has_value();}
    // 两手独立声明输入能力；优先级较高者获胜，同优先级按槽位稳定排序。
    ResolvedBinding binding(uint32_t main,uint32_t off,InputChannel channel)const noexcept;
    bool occupies_off_hand(uint32_t gear)const noexcept{return profile(gear).occupies_off_hand;}
    float base_attack(uint32_t gear)const noexcept{
        const auto& attack=profile(gear).attack;
        return attack?attack->base_attack:0.f;
    }
    double range(uint32_t gear)const noexcept;
    double max_range()const noexcept{return max_range_;}
    double draw_time(uint32_t gear)const noexcept;
    bool projectile(uint32_t gear)const noexcept{return profile(gear).attack&&profile(gear).attack->projectile.has_value();}
    bool gathers(uint32_t gear,const AbilitySystem& abilities) const noexcept;
private:
    std::vector<WeaponProfile> profiles_{1};
    double max_range_=0;
};
}
