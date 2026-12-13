#pragma once

#include <cstdint>
#include <limits>
#include <optional>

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

struct DistanceBandsConfig {
    double near_distance;
    double far_distance;
    double hysteresis;
    double protected_radius = 0;
    bool operator==(const DistanceBandsConfig&) const = default;
};

class DistanceBands {
public:
    // 统一使用宿主的距离单位。保护半径可以临时扩大完整更新范围。
    DistanceBands(double near_distance, double far_distance, double hysteresis,
                  double protected_radius = 0);
    [[nodiscard]] DistanceBandsConfig config() const noexcept { return config_; }
    [[nodiscard]] bool validate_config(const DistanceBandsConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(DistanceBandsConfig config) noexcept;
    [[nodiscard]] double query_radius() const noexcept { return thresholds_.far_exit; }
    [[nodiscard]] Level classify(double nearest_distance, Level previous,
                                 bool force_full = false) const noexcept;

private:
    struct Thresholds {
        double near_enter, near_exit, far_enter, far_exit;
    };
    static std::optional<Thresholds> make_thresholds(const DistanceBandsConfig& config) noexcept;

    DistanceBandsConfig config_;
    Thresholds thresholds_;
};

// 同一分级可分别查询多个更新通道，实际调度由宿主负责。
struct UpdateRates {
    std::uint32_t full_hz = 0;
    std::uint32_t reduced_hz = 0;
    std::uint32_t minimal_hz = 0;

    [[nodiscard]] std::uint32_t recommended_hz(Level level) const noexcept;
};

}
