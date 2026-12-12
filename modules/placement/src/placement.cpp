#include "gamekit/placement/placement.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <numbers>

namespace gamekit::placement {
namespace {

bool positive(double x) { return std::isfinite(x) && x > 0; }
bool nonnegative(double x) { return std::isfinite(x) && x >= 0; }

bool valid(const Footprint& footprint) {
    // 为中心差、旋转后的角点和投影求和预留数值范围。
    constexpr double limit = std::numeric_limits<double>::max() / 16;
    if (!(std::abs(footprint.center.x) <= limit && std::abs(footprint.center.y) <= limit))
        return false;
    if (const auto* disk = std::get_if<Circle>(&footprint.shape))
        return positive(disk->radius) && disk->radius <= limit;
    const auto& box = std::get<Rectangle>(footprint.shape);
    return positive(box.half_width) && box.half_width <= limit &&
           positive(box.half_height) && box.half_height <= limit && std::isfinite(box.rotation_rad);
}

Error compare(double distance, double contact, double clearance) {
    if (!std::isfinite(contact + clearance)) return Error::invalid_input;
    if (distance < contact) return Error::overlap;
    if (distance < contact + clearance) return Error::insufficient_clearance;
    return Error::none;
}

Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
double dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

struct Box {
    Point center, u, v;
    double half_width, half_height;

    explicit Box(const Footprint& footprint) : center(footprint.center) {
        const auto& rect = std::get<Rectangle>(footprint.shape);
        half_width = rect.half_width;
        half_height = rect.half_height;
        // 半周旋转不改变占地。直角旋转保持精确轴向，避免相切被判为重叠。
        const double angle = std::remainder(rect.rotation_rad, std::numbers::pi);
        u = std::abs(angle) == std::numbers::pi / 2 ? Point{0, 1} : Point{std::cos(angle), std::sin(angle)};
        v = {-u.y, u.x};
    }

    double distance_to(Point p) const {
        const auto delta = p - center;
        return std::hypot(std::max(0., std::abs(dot(delta, u)) - half_width),
                          std::max(0., std::abs(dot(delta, v)) - half_height));
    }

    bool separates(const Box& other) const {
        const auto delta = other.center - center;
        const double c = std::abs(dot(u, other.u)), s = std::abs(dot(u, other.v));
        return std::abs(dot(delta, u)) >= half_width + (c * other.half_width + s * other.half_height) ||
               std::abs(dot(delta, v)) >= half_height + (s * other.half_width + c * other.half_height);
    }

    bool corners_too_close(const Box& other, double clearance) const {
        for (double x : {-half_width, half_width}) {
            for (double y : {-half_height, half_height}) {
                const Point corner{center.x + x * u.x + y * v.x, center.y + x * u.y + y * v.y};
                if (other.distance_to(corner) < clearance) return true;
            }
        }
        return false;
    }
};

Error check_pair(const Footprint& a, const Footprint& b, double clearance) {
    const auto* left = std::get_if<Circle>(&a.shape);
    const auto* right = std::get_if<Circle>(&b.shape);
    if (left && right) {
        const auto delta = b.center - a.center;
        return check_circles(*left, *right, std::hypot(delta.x, delta.y), clearance);
    }
    if (left) return compare(Box(b).distance_to(a.center), left->radius, clearance);
    if (right) return compare(Box(a).distance_to(b.center), right->radius, clearance);

    // 分离轴判重叠。分离后，最近点对至少包含一个顶点，斜对角净距须按欧氏距离计算。
    const Box first(a), second(b);
    if (!first.separates(second) && !second.separates(first)) return Error::overlap;
    if (clearance > 0 && (first.corners_too_close(second, clearance) ||
                          second.corners_too_close(first, clearance)))
        return Error::insufficient_clearance;
    return Error::none;
}
}

Error check_circles(Circle candidate, Circle obstacle, double center_distance, double clearance) noexcept {
    if (!positive(candidate.radius) || !positive(obstacle.radius) ||
        !nonnegative(center_distance) || !nonnegative(clearance))
        return Error::invalid_input;
    return compare(center_distance, candidate.radius + obstacle.radius, clearance);
}

Check check_placement(const Footprint& candidate, std::span<const Obstacle> obstacles,
                      bool terrain_allowed) noexcept {
    if (!valid(candidate)) return {Error::invalid_input};
    if (!terrain_allowed) return {Error::unsuitable_terrain};
    for (std::size_t i = 0; i < obstacles.size(); ++i) {
        const auto& [footprint, clearance] = obstacles[i];
        if (!valid(footprint) || !nonnegative(clearance)) return {Error::invalid_input, i};
        const auto error = check_pair(candidate, footprint, clearance);
        if (error != Error::none) return {error, i};
    }
    return {};
}
}
