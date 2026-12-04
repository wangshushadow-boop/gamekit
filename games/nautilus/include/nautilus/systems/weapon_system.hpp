#pragma once
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/gear_catalog.hpp"
#include <optional>
#include "nautilus/actor/actor_command.hpp"
namespace nautilus {
// range_source 引用现有 F8 可调参数；单件武器也可通过 range_m 覆盖。
enum class RangeSource : uint8_t { normal, sword, axe, bow };
// 攻击与格挡分别定义；不再通过装备类别或互斥布尔字段描述能力。
// 挂点是表现几何语义，不用于决定输入通道。
enum class CombatSocket : uint32_t { weapon=0,shield=1,projectile=2 };
struct AttackCapability {
    uint32_t moveset_index=0;
    CombatSocket socket=CombatSocket::weapon;
    RangeSource range_source=RangeSource::normal;
    double range_m=0;
    double draw_s=0,projectile_speed_mps=0; // 0 使用现有世界调参默认值
};
struct GuardCapability {
    std::string geometry; // 引用 geometry.yaml 的格挡盒 ID
    CombatSocket socket=CombatSocket::weapon;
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
    bool occupies_off_hand=false; // 持弓等资源占用副手时，不允许副手能力参与解析
};
// 以装备定义编号索引能力配置；不拥有物品、属性或装备状态。
class WeaponSystem {
public:
    void load(const std::filesystem::path& root,const AbilitySystem& abilities){load(root,abilities,GearCatalog::load(root));}
    void load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog);
    const WeaponProfile& profile(uint32_t gear) const noexcept;
    uint32_t moveset_index(uint32_t gear)const noexcept{const auto& p=profile(gear);return p.attack?p.attack->moveset_index:0;}
    bool can_guard(uint32_t gear)const noexcept{return profile(gear).guard.has_value();}
    // 两手独立声明输入能力；优先级较高者获胜，同优先级按槽位稳定排序。
    ResolvedBinding binding(uint32_t main,uint32_t off,InputChannel channel)const noexcept;
    bool occupies_off_hand(uint32_t gear)const noexcept{return profile(gear).occupies_off_hand;}
    double range(uint32_t gear,const Config& config,double normal_range) const noexcept;
    double max_range(const Config& config,double normal_range) const noexcept;
    double draw_time(uint32_t gear,const Config& config) const noexcept;
    double projectile_speed(uint32_t gear,const Config& config) const noexcept;
    bool projectile(uint32_t gear,const AbilitySystem& abilities) const noexcept;
    bool gathers(uint32_t gear,const AbilitySystem& abilities) const noexcept;
private:
    std::vector<WeaponProfile> profiles_{1};
    double max_override_=0;
};
}
