#pragma once

#include <cstdint>
#include <limits>

namespace gamekit::significance {

enum class Level : std::uint8_t { full, reduced, minimal };

// 每个对象每轮从空集合开始，按观察者逐个合并距离。空集合的最近距离为正无穷。
class ObserverDistances {
public:
    void observe(double distance) noexcept;
    [[nodiscard]] double nearest() const noexcept { return nearest_; }

private:
    double nearest_ = std::numeric_limits<double>::infinity();
};

class DistanceBands {
public:
    // 统一使用宿主的距离单位。保护半径可以临时扩大完整更新范围。
    DistanceBands(double near_distance, double far_distance, double hysteresis,
                  double protected_radius = 0);
    [[nodiscard]] double query_radius() const noexcept { return far_exit_; }
    [[nodiscard]] Level classify(double nearest_distance, Level previous,
                                 bool force_full = false) const noexcept;

private:
    double near_enter_, near_exit_, far_enter_, far_exit_;
};

// 同一分级可分别查询多个更新通道，实际调度由宿主负责。
struct UpdateRates {
    std::uint32_t full_hz = 0;
    std::uint32_t reduced_hz = 0;
    std::uint32_t minimal_hz = 0;

    [[nodiscard]] std::uint32_t recommended_hz(Level level) const noexcept;
};

}
