#include "gamekit/movement/trajectory.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>

namespace gamekit::movement {
namespace {
constexpr double eps = 16 * std::numeric_limits<double>::epsilon();

bool touching(double distance, double threshold) noexcept {
    return distance <= threshold + eps * threshold;
}

bool finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool valid(Trajectory path) noexcept {
    if (path.segments.empty() || !finite(path.position) || !finite(path.velocity)) return false;
    double time = 0;
    for (const auto& segment : path.segments) {
        const double end = time + segment.duration_s;
        if (!(end > time) || !std::isfinite(end) || !finite(segment.acceleration)) return false;
        time = end;
    }
    return true;
}

TrajectorySample advance(TrajectorySample state, Vec3 acceleration, double dt) noexcept {
    const auto step = integrate(state.velocity, acceleration, dt);
    return {math::add(state.position, step.delta), step.velocity};
}

// 区间内条件由假变真。收敛到相邻的浮点数，避免固定时间步长漏掉短暂接触。
double bisect(double lo, double hi, auto reached) noexcept {
    for (;;) {
        const double mid = std::midpoint(lo, hi);
        if (mid == lo || mid == hi) return hi;
        if (reached(mid)) hi = mid;
        else lo = mid;
    }
}

// 用段内进度 u 表示相对位置 r=p+vu+hu²。距离平方的导数是 2g，g=r·r'。
// 先按 g' 的两个根划分单调区间，再分别求 g 的零点。
std::array<double, 4> partitions(Vec3 p, Vec3 v, Vec3 h) noexcept {
    const double a = 6 * math::dot(h, h);
    const double b = 6 * math::dot(v, h);
    const double c = math::dot(v, v) + 2 * math::dot(p, h);
    const double discriminant = b * b - 4 * a * c;
    if (a == 0 || discriminant < 0) return {0, 0, 0, 1};
    if (discriminant == 0) {
        const double x = std::clamp(-b / (2 * a), 0., 1.);
        return {0, x, x, 1};
    }
    const double q = -.5 * (b + std::copysign(std::sqrt(discriminant), b));
    const double x = std::clamp(q / a, 0., 1.);
    const double y = std::clamp(c / q, 0., 1.);
    return {0, std::min(x, y), std::max(x, y), 1};
}

bool inspect_interval(TrajectorySample state, Vec3 acceleration, double begin, double dt,
                      double contact, EncounterPrediction& result) noexcept {
    const Vec3 p = state.position;
    const Vec3 v = math::scale(state.velocity, dt);
    const Vec3 h = math::scale(math::scale(acceleration, dt), .5 * dt);
    if (!finite(v) || !finite(h)) return false;
    // 同比例缩放三个系数，避免求导和判别式中的连乘溢出。
    const double scale = std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z),
                                   std::abs(v.x), std::abs(v.y), std::abs(v.z),
                                   std::abs(h.x), std::abs(h.y), std::abs(h.z),
                                   std::numeric_limits<double>::min()});
    const double factor = std::scalbn(1., -std::ilogb(scale));
    const Vec3 pn = math::scale(p, factor);
    const Vec3 vn = math::scale(v, factor);
    const Vec3 hn = math::scale(h, factor);
    const auto slope = [&](double u) {
        const auto hu = math::scale(hn, u);
        const auto r = math::add(pn, math::scale(math::add(vn, hu), u));
        return math::dot(r, math::add(vn, math::scale(hu, 2)));
    };
    double previous = 0;
    const auto visit = [&](double u) {
        const auto r = advance(state, acceleration, u * dt).position;
        // 仅按各轴自己的运算量判断相消误差，长距离移动不应掩盖横向间隙。
        const auto residual = [u](double value, double p0, double v0, double h0) {
            const double bound = std::max({std::abs(p0), std::abs(v0 * u), std::abs(h0 * u * u)});
            return std::abs(value) <= eps * bound ? 0. : value;
        };
        const double d = std::hypot(residual(r.x, p.x, v.x, h.x),
                                    residual(r.y, p.y, v.y, h.y),
                                    residual(r.z, p.z, v.z, h.z));
        if (!std::isfinite(d)) return false;
        if (d < result.closest_distance_m * (1 - eps)) {
            result.closest_distance_m = d;
            result.closest_time_s = begin + u * dt;
        }
        if (!result.first_contact_s && touching(d, contact)) {
            // 相切直接采用极小值时刻。已进入内部时，在前一单调区间找首次接触。
            const double entry = d >= contact * (1 - eps) ? u : bisect(previous, u, [&](double t) {
                const auto point = advance(state, acceleration, t * dt).position;
                return std::hypot(point.x, point.y, point.z) <= contact;
            });
            result.first_contact_s = begin + entry * dt;
        }
        previous = u;
        return true;
    };

    const auto cuts = partitions(pn, vn, hn);
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        const double lo = cuts[i - 1], hi = cuts[i];
        if (lo == hi) continue;
        const double left = slope(lo), right = slope(hi);
        if ((left < 0 && right > 0) || (left > 0 && right < 0)) {
            const double root = bisect(lo, hi, [&](double u) {
                return left < 0 ? slope(u) >= 0 : slope(u) <= 0;
            });
            if (!visit(root)) return false;
        }
        if (!visit(hi)) return false;
    }
    return true;
}
}

std::optional<TrajectorySample> sample_trajectory(Trajectory path, double elapsed_s) noexcept {
    if (!valid(path) || elapsed_s < 0 || !std::isfinite(elapsed_s)) return std::nullopt;
    TrajectorySample state{path.position, path.velocity};
    double begin = 0;
    for (const auto& segment : path.segments) {
        const double end = begin + segment.duration_s;
        state = advance(state, segment.acceleration, std::min(elapsed_s, end) - begin);
        if (!finite(state.position) || !finite(state.velocity)) return std::nullopt;
        if (elapsed_s <= end) return state;
        begin = end;
    }
    return std::nullopt;
}

std::optional<EncounterPrediction> predict_encounter(
    Trajectory a, Trajectory b, double contact_distance_m) noexcept {
    if (!valid(a) || !valid(b) || contact_distance_m < 0 || !std::isfinite(contact_distance_m))
        return std::nullopt;
    TrajectorySample relative{math::sub(a.position, b.position), math::sub(a.velocity, b.velocity)};
    const auto p = relative.position;
    EncounterPrediction result{std::hypot(p.x, p.y, p.z), 0, std::nullopt};
    if (!std::isfinite(result.closest_distance_m)) return std::nullopt;
    if (touching(result.closest_distance_m, contact_distance_m)) result.first_contact_s = 0;

    // 沿两条时间轴同步推进。任意一方切段时，相对位置和速度连续，加速度重新计算。
    double begin = 0, end_a = a.segments.front().duration_s, end_b = b.segments.front().duration_s;
    while (true) {
        const double end = std::min(end_a, end_b);
        const auto acc = math::sub(a.segments.front().acceleration, b.segments.front().acceleration);
        if (!inspect_interval(relative, acc, begin, end - begin, contact_distance_m, result))
            return std::nullopt;
        relative = advance(relative, acc, end - begin);
        if (!finite(relative.position) || !finite(relative.velocity)) return std::nullopt;
        begin = end;
        if (end == end_a) {
            a.segments = a.segments.subspan(1);
            if (a.segments.empty()) break;
            end_a += a.segments.front().duration_s;
        }
        if (end == end_b) {
            b.segments = b.segments.subspan(1);
            if (b.segments.empty()) break;
            end_b += b.segments.front().duration_s;
        }
    }
    return result;
}
}
