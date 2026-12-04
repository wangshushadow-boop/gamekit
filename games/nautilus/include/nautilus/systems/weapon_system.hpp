#pragma once
#include "nautilus/systems/ability_system.hpp"
#include "nautilus/nautilus_config.hpp"
#include "nautilus/systems/gear_catalog.hpp"
namespace nautilus {
// range_source 引用现有 F8 可调参数；单件武器也可通过 range_m 覆盖。
enum class RangeSource : uint8_t { normal, sword, axe, bow };
struct WeaponProfile {
    uint32_t moveset_index=0;
    RangeSource range_source=RangeSource::normal;
    double range_m=0;
    double draw_s=0,projectile_speed_mps=0; // 0 使用现有世界调参默认值
    bool guard=false;
};
// 以装备定义编号索引能力配置；不拥有物品、属性或装备状态。
class WeaponSystem {
public:
    void load(const std::filesystem::path& root,const AbilitySystem& abilities){load(root,abilities,GearCatalog::load(root));}
    void load(const std::filesystem::path& root,const AbilitySystem& abilities,const GearCatalog& catalog);
    const WeaponProfile& profile(uint32_t gear) const noexcept;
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
