#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::growth {

struct Interval {
    double elapsed_s;
    double multiplier = 1;
};

// 剩余秒数由宿主持有。成熟后停在零，不自动开始下一轮。
[[nodiscard]] double advance(double remaining_s, Interval interval);
[[nodiscard]] double advance_segments(double remaining_s, std::span<const Interval> intervals);

struct Progress {
    std::size_t stage;
    double fraction;
    bool mature;
};

struct CycleConfig {
    double duration_s;
    std::vector<double> stage_starts_s;
    bool operator==(const CycleConfig&) const = default;
};

class Cycle {
public:
    // 阶段 0 和成熟阶段隐含，只传入中间阶段的起始秒数。构造后不再借用切片。
    explicit Cycle(double duration_s, std::span<const double> stage_starts_s = {});
    [[nodiscard]] CycleConfig config() const { return config_; }
    // 可传入共用该周期的对象倒计时。全部通过旧周期校验后，按新时长等比换算。
    [[nodiscard]] bool validate_config(const CycleConfig& config,
                                       std::span<const double> remaining_s = {}) const noexcept;
    [[nodiscard]] bool apply_config(CycleConfig config, std::span<double> remaining_s = {}) noexcept;
    double duration_s() const noexcept { return config_.duration_s; }
    bool valid(double remaining_s) const noexcept;
    [[nodiscard]] Progress progress(double remaining_s) const;

    // 旧周期剩余秒数为正时返回空。发放成功后由宿主提交新周期的剩余秒数。
    [[nodiscard]] std::optional<double> after_harvest(double remaining_s, std::size_t from_stage = 0) const;

private:
    CycleConfig config_;
};

} // namespace gamekit::growth
