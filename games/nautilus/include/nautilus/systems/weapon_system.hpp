#pragma once
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/gear_catalog.hpp"
#include <optional>
namespace nautilus {
// range_source 引用现有 F8 可调参数；单件武器也可通过 range_m 覆盖。
enum class RangeSource : uint8_t { normal, sword, axe, bow };
// 攻击与格挡分别定义；不再通过装备类别或互斥布尔字段描述能力。
struct AttackCapability {
    uint32_t moveset_index=0;
    RangeSource range_source=RangeSource::normal;
    double range_m=0;
    double draw_s=0,projectile_speed_mps=0; // 0 使用现有世界调参默认值
};
// 挂点语义沿用统一采样协议：主手刃、盾牌、持弓挂点。
enum class GuardSocket : uint32_t { weapon=0,shield=1,projectile=2 };
struct GuardCapability {
    std::string geometry; // 引用 geometry.yaml 的格挡盒 ID
    GuardSocket socket=GuardSocket::weapon;
};
struct WeaponProfile {
    std::optional<AttackCapability> attack;
    std::optional<GuardCapability> guard;
};
// 以装备定义编号索引能力配置；不拥有物品、属性或装备状态。
class WeaponSystem {
public:
    void load(const std::filesystem::path& root,const AbilitySystem& abilities){load(root,abilities,GearCatalog::load(root));}
    void load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog);
    const WeaponProfile& profile(uint32_t gear) const noexcept;
    uint32_t moveset_index(uint32_t gear)const noexcept{const auto& p=profile(gear);return p.attack?p.attack->moveset_index:0;}
    bool can_guard(uint32_t gear)const noexcept{return profile(gear).guard.has_value();}
    // P1 保留主攻/次动作绑定：副手有效格挡优先，主手格挡作为独立能力。
    uint32_t guard_gear(uint32_t main,uint32_t off,const AbilitySystem& abilities)const noexcept;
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
