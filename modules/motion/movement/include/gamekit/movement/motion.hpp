#pragma once
#include "gamekit/common/math.hpp"
#include <limits>

namespace gamekit::movement {
using math::Vec3;

// 米、秒、弧度。宿主提供同一参考系下的输入，并决定如何提交位移。
struct LinearStep {
    Vec3 delta;
    Vec3 velocity;
};
struct AxisStep {
    double delta;
    double velocity;
};

// 恒加速度积分。步长无效或任一轴加速度非有限时，不产生位移并保留原速度。
AxisStep integrate(double velocity,double acceleration,double dt) noexcept;
LinearStep integrate(Vec3 velocity,Vec3 acceleration,double dt) noexcept;

// 方向为单位向量，速度可为负。限幅作用于本步的有符号距离。
Vec3 displacement(Vec3 direction,double speed,double dt,
                  double limit_m=std::numeric_limits<double>::infinity()) noexcept;

// 定时位移只计算本步用量，剩余距离与时长由宿主保存。
struct DistanceStep {
    double distance_m;
    double seconds;
};
DistanceStep step_distance(double remaining_m,double remaining_s,double dt) noexcept;

// 法线和旋转轴为单位向量。旋转按右手定则，不归一化结果。
Vec3 project_on_plane(Vec3 value,Vec3 normal) noexcept;
Vec3 rotate_about_axis(Vec3 value,Vec3 axis,double radians) noexcept;
}
