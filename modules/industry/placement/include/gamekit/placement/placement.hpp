#pragma once

#include <cstddef>
#include <span>
#include <variant>

namespace gamekit::placement {

struct Point {
    double x{}, y{};
};
struct Circle {
    double radius{};
};
struct Rectangle {
    double half_width{}, half_height{};
    double rotation_rad{}; // 绕中心逆时针旋转，零角时宽边沿 X 轴。
};
struct Footprint {
    Point center;
    std::variant<Circle, Rectangle> shape;
};
struct Obstacle {
    Footprint footprint;
    double clearance{}; // 两个轮廓之间所需的最小净距。
};

enum class Error { none, invalid_input, unsuitable_terrain, overlap, insufficient_clearance };

struct Check {
    Error error{};
    std::size_t obstacle_index{std::dynamic_extent}; // 与障碍无关时无下标。
    explicit operator bool() const noexcept { return error == Error::none; }
};

// 宿主直接提供圆心距离，例如球面弧长。相切且净距要求为零时通过。
[[nodiscard]] Error check_circles(Circle candidate, Circle obstacle, double center_distance,
                                  double clearance = 0) noexcept;

// 宿主将候选及障碍转换到同一平面，按输入顺序返回首个失败原因。
[[nodiscard]] Check check_placement(const Footprint& candidate, std::span<const Obstacle> obstacles,
                                    bool terrain_allowed = true) noexcept;

}
