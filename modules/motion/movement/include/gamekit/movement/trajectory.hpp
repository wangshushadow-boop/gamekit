#pragma once

#include "gamekit/movement/motion.hpp"
#include <optional>
#include <span>

namespace gamekit::movement {
struct TrajectorySegment {
    double duration_s;
    Vec3 acceleration;  // 段内恒定，单位米/秒²
};

// 宿主持有分段数据。初始位置、速度和各段加速度使用同一参考系。
struct Trajectory {
    Vec3 position;
    Vec3 velocity;
    std::span<const TrajectorySegment> segments;
};

struct TrajectorySample {
    Vec3 position;
    Vec3 velocity;
};

struct EncounterPrediction {
    double closest_distance_m;
    double closest_time_s;
    std::optional<double> first_contact_s;  // 未进入给定距离时为空
};

// 时间从零开始，包含终点。轨迹无效或采样越界返回空。
[[nodiscard]] std::optional<TrajectorySample> sample_trajectory(
    Trajectory trajectory, double elapsed_s) noexcept;

// 两条轨迹同时开始，只预测到较早的终点。接触距离以米为单位，须非负。
[[nodiscard]] std::optional<EncounterPrediction> predict_encounter(
    Trajectory a, Trajectory b, double contact_distance_m) noexcept;
}
