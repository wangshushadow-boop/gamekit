#pragma once

#include <optional>
#include <span>

namespace gamekit::environment {

struct SafeRange {
    double minimum;
    double maximum;
};

struct Interval {
    double value;
    double duration_s;
};

// 低于下限和高于上限的暴露量分别累计，单位均为环境读数单位乘秒。
struct Exposure {
    double below;
    double above;
    bool operator==(const Exposure&) const = default;
};

// 安全区间包含两端。只在调用期间读取分段，非法输入或溢出返回空。
[[nodiscard]] std::optional<Exposure> calculate_exposure(
    SafeRange range, std::span<const Interval> intervals) noexcept;

} // namespace gamekit::environment
