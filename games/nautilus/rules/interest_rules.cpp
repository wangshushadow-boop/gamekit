#include "nautilus/rules/interest_rules.hpp"
#include <cmath>
#include "nautilus/rules/config_document.hpp"

namespace nautilus::lan {
InterestRules load_interest_rules(const std::filesystem::path& root){
    const auto node=load_section(root,"runtime.interest");
    if(!node.IsMap()||node.size()!=10)throw std::runtime_error("距离订阅配置字段无效");
    InterestRules rules{
        node["near_m"].as<double>(),node["mid_m"].as<double>(),node["enter_m"].as<double>(),
        node["leave_m"].as<double>(),
        node["near_ticks"].as<unsigned>(),node["mid_ticks"].as<unsigned>(),node["far_ticks"].as<unsigned>(),
        node["combat_hold_ticks"].as<unsigned>(),node["snapshot_rows"].as<unsigned>(),node["motion_rows"].as<unsigned>()
    };
    if(!(0<rules.near_m&&rules.near_m<rules.mid_m&&rules.mid_m<rules.enter_m&&rules.enter_m<rules.leave_m&&
         std::isfinite(rules.leave_m)&&
         rules.near_ticks>=2&&rules.near_ticks<=rules.mid_ticks&&rules.mid_ticks<=rules.far_ticks&&
         rules.combat_hold_ticks&&rules.snapshot_rows>=2&&rules.motion_rows))
        throw std::runtime_error("距离订阅配置无效");
    return rules;
}
}
