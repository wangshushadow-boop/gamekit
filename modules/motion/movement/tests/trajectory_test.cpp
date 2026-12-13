#include "gamekit/movement/trajectory.hpp"
#include <cmath>
#include <limits>

using namespace gamekit::movement;

namespace {
bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

constexpr TrajectorySegment coast[]{{4, {}}};
constexpr Trajectory origin{{}, {}, coast};
}

int main() {
    const TrajectorySegment steps[]{{2, {2, 0, 0}}, {1, {-1, 1, -2}}};
    const Trajectory path{{1, 2, 3}, {0, 1, -1}, steps};
    const auto start = sample_trajectory(path, 0);
    const auto knot = sample_trajectory(path, 2);
    const auto mid = sample_trajectory(path, 2.5);
    const auto end = sample_trajectory(path, 3);
    if (!start || start->position.z != 3 || start->velocity.y != 1 ||
        !knot || knot->position.x != 5 || knot->velocity.x != 4 ||
        !mid || mid->position.x != 6.875 || mid->position.y != 4.625 || mid->position.z != .25 ||
        !end || end->position.z != -1 || end->velocity.z != -3) return 1;
    if (sample_trajectory(path, -.1) || sample_trajectory(path, 3.1)) return 2;

    // 两边分别在 1 秒和 2 秒变速。进入接触范围后，继续求整个时段的最近点。
    const TrajectorySegment left[]{{1, {}}, {3, {2, 0, 0}}};
    const TrajectorySegment right[]{{2, {}}, {1, {-2, 0, 0}}};
    const Trajectory a{{}, {}, left}, b{{4, 0, 0}, {}, right};
    for (const auto result : {predict_encounter(a, b, 1.5), predict_encounter(b, a, 1.5)}) {
        if (!result || !result->first_contact_s || !near(*result->first_contact_s, 2.5) ||
            !near(result->closest_time_s, (3 + std::sqrt(7.)) / 2) ||
            !near(result->closest_distance_m, 0)) return 3;
    }

    // x=t²-4t+2 在同一段内穿过原点两次，两个端点均在阈值外。
    const TrajectorySegment thrust[]{{4, {2, 0, 0}}};
    const auto twice = predict_encounter({{2, 0, 0}, {-4, 0, 0}, thrust}, origin, 0);
    if (!twice || !twice->first_contact_s || !near(*twice->first_contact_s, 2 - std::sqrt(2.)) ||
        !near(twice->closest_time_s, *twice->first_contact_s)) return 4;

    const Trajectory arc{{-2, 3, 4}, {}, thrust};
    const auto tangent = predict_encounter(arc, origin, 5);
    const auto miss = predict_encounter(arc, origin, 5 - 1e-8);
    if (!tangent || !tangent->first_contact_s || !near(*tangent->first_contact_s, std::sqrt(2.)) ||
        !miss || miss->first_contact_s || !near(miss->closest_distance_m, 5) ||
        !near(miss->closest_time_s, std::sqrt(2.))) return 5;

    const auto overlap = predict_encounter({{0, 0, 1}, {0, 0, -1}, coast}, origin, 2);
    const auto parallel = predict_encounter({{3, 0, 0}, {}, coast}, origin, 2);
    if (!overlap || overlap->first_contact_s != 0 || !near(overlap->closest_time_s, 1) ||
        !parallel || parallel->first_contact_s || parallel->closest_time_s != 0 ||
        parallel->closest_distance_m != 3) return 6;

    const TrajectorySegment short_steps[]{{.5, {}}, {.5, {}}};
    const auto shorter = predict_encounter({{0, 0, 3}, {0, 0, -2}, short_steps}, origin, 1);
    if (!shorter || shorter->first_contact_s != 1 || shorter->closest_time_s != 1 ||
        shorter->closest_distance_m != 1) return 7;

    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    for (double value : {nan, inf, -1., 0.}) {
        const TrajectorySegment invalid[]{{1, {}}, {value, {}}};
        if (sample_trajectory({{}, {}, invalid}, 0) ||
            predict_encounter(origin, {{}, {}, invalid}, 1)) return 8;
    }
    const TrajectorySegment bad[]{{1, {0, nan, 0}}};
    for (Trajectory invalid : {Trajectory{}, Trajectory{{inf, 0, 0}, {}, coast},
                               Trajectory{{}, {0, 0, nan}, coast}, Trajectory{{}, {}, bad}}) {
        if (sample_trajectory(invalid, .5) || predict_encounter(invalid, origin, 0)) return 9;
    }
    for (double value : {nan, inf, -1.}) {
        if (sample_trajectory(path, value) || predict_encounter(a, b, value)) return 10;
    }
    const Trajectory overflow{{}, {1e308, 0, 0}, coast};
    if (sample_trajectory(overflow, 4) || predict_encounter(overflow, origin, 0)) return 11;

    // 很长的飞行距离不能抹掉横向间隙，也不能把起点外的最近时刻提前。
    const auto offset = predict_encounter({{-1e12, .001, 0}, {1e12, 0, 0}, coast}, origin, 0);
    if (!offset || offset->first_contact_s || !near(offset->closest_distance_m, .001) ||
        !near(offset->closest_time_s, 1)) return 12;

    // 反向折返时相对速度和距离同时为零，距离平方的导数有三重根。
    const auto reversal = predict_encounter({{1, 0, 0}, {-2, 0, 0}, thrust}, origin, 0);
    if (!reversal || !reversal->first_contact_s || !near(*reversal->first_contact_s, 1) ||
        !near(reversal->closest_time_s, 1)) return 13;

    const auto boundary = predict_encounter({{.1 + .2, 0, 0}, {}, coast}, origin, .3);
    if (!boundary || boundary->first_contact_s != 0 || boundary->closest_time_s != 0) return 14;
}
