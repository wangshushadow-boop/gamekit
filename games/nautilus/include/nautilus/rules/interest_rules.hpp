#pragma once
#include <filesystem>

namespace nautilus::lan {
struct InterestRules {
    double near_m, mid_m, enter_m, leave_m;
    unsigned near_ticks, mid_ticks, far_ticks, combat_hold_ticks, snapshot_rows, motion_rows;
};
InterestRules load_interest_rules(const std::filesystem::path& root);

}
