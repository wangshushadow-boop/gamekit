#pragma once
#include <godot_cpp/classes/geometry3d.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <cmath>
#include <cstdint>

namespace gamekit::godot_adapter {
// 使用 Godot 原生 Geometry3D，不维护随渲染帧更新的第二套碰撞状态。
inline int32_t segment_query(void*,const double* segment,const double* spheres,uint32_t count,
    double radius,double margin,int32_t escape){
    using godot::Vector3;
    const Vector3 a(segment[0],segment[1],segment[2]),b(segment[3],segment[4],segment[5]);
    // Godot 默认 Vector3 单精度，保留微小数值容差。
    constexpr double epsilon=1e-6;
    for(uint32_t i=0;i<count;++i){
        const auto* s=spheres+4*i;
        const Vector3 center(s[0],s[1],s[2]);
        const double r=radius>0?2*radius*std::sin((s[3]+margin)/(2*radius)):s[3]+margin;
        const double start2=a.distance_squared_to(center),end2=b.distance_squared_to(center);
        const double near2=a==b?start2:godot::Geometry3D::get_singleton()->get_closest_point_to_segment(center,a,b).distance_squared_to(center);
        if(escape&&start2<r*r&&end2>start2+epsilon&&near2>=start2-epsilon)continue;
        if(near2<r*r-epsilon)return 1;
    }
    return 0;
}
}
