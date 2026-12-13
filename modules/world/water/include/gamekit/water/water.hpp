#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace gamekit::water {

struct Region {
    double elevation_m = 0;
    double area_m2 = 1;
    std::optional<double> spill_level_m = std::nullopt; // 省略表示没有外部溢流口
    bool operator==(const Region&) const = default;
};

struct Boundary {
    std::size_t from = 0;
    std::size_t to = 0;
    double max_flow_m3_s = 0;
    bool blocked = false;
    bool operator==(const Boundary&) const = default;
};

struct WaterConfig {
    std::vector<Region> regions;
    std::vector<Boundary> boundaries;
    bool operator==(const WaterConfig&) const = default;
};

struct WaterSnapshot {
    WaterConfig config;
    std::vector<double> volumes_m3;
    bool operator==(const WaterSnapshot&) const = default;
};

struct Exchange {
    double inflow_m3_s = 0;
    double outflow_m3_s = 0; // 请求取水速率，实际取水量见 withdrawn_m3
};

struct RegionResult {
    double volume_m3 = 0;
    double level_m = 0;
    double inflow_m3 = 0;
    double withdrawn_m3 = 0;
    double overflow_m3 = 0;
};

struct StepResult {
    std::vector<RegionResult> regions;
    std::vector<double> flow_m3_s; // 按边界下标，正为 from 到 to，负为反向
    std::vector<std::size_t> affected; // 本步发生水量交换或溢出的区域，升序去重
};

// 同一实例串行调用。区域和边界编号均为本实例当前配置中的零起始下标。
class Water {
public:
    [[nodiscard]] WaterSnapshot capture() const { return state_; }
    [[nodiscard]] bool restore(WaterSnapshot snapshot);

    // 调整采样与边界时按下标保留水量。增删区域需由宿主显式重建快照。
    [[nodiscard]] WaterConfig config() const { return state_.config; }
    [[nodiscard]] bool validate_config(const WaterConfig& config) const;
    [[nodiscard]] bool apply_config(WaterConfig config);

    [[nodiscard]] std::optional<double> volume_m3(std::size_t region) const noexcept;
    [[nodiscard]] std::optional<double> level_m(std::size_t region) const noexcept;

    // 只在调用期间借用输入。留空表示无外部交换，否则每个区域一项。
    [[nodiscard]] std::optional<StepResult> step(double elapsed_s, std::span<const Exchange> exchanges = {});

private:
    WaterSnapshot state_;
};

} // namespace gamekit::water
