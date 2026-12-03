#ifndef GAMEKIT_SPATIAL_TYPES_H
#define GAMEKIT_SPATIAL_TYPES_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* 同步几何查询：segment 为起终点 xyz（米），spheres 为 count 行 xyz + 足迹半径（米）。
 * surface_radius_m 是球面半径（0 表示平面）；clearance_m 为移动体余量。
 * allow_escape=1 允许从重叠处向外退出。返回 0 通行、1 阻挡、负数失败（按阻挡处理）。
 * 指针仅在调用期间有效；禁止回调游戏 API、持有指针或异步执行。 */
typedef int32_t (*gamekit_segment_query)(void* user,const double* segment,const double* spheres,
    uint32_t count,double surface_radius_m,double clearance_m,int32_t allow_escape);
/* 球面运动请求：p/f 为单位径向/切向；障碍物坐标及距离均为米。
 * 实际移动专用；可达性探测不得调用运动提供者。成功返回 0，失败禁止推进。
 * 提供者是运动结果的唯一计算方；业务只缓存结果用于判定和存档。
 * 不得持有指针、回调游戏 API 或异步执行。 */
typedef struct gamekit_surface_motion_request {
    double p[3], f[3];
    double distance_m, radius_m, clearance_m;
    int32_t avoid, slide;
} gamekit_surface_motion_request;
typedef struct gamekit_surface_motion_result {
    double p[3], f[3];
    int32_t blocked;
} gamekit_surface_motion_result;
typedef int32_t (*gamekit_surface_motion)(void* user,
    const gamekit_surface_motion_request* request,const double* spheres,uint32_t count,
    gamekit_surface_motion_result* result);
/* 径向跳跃/重力积分：米、米/秒、米/秒²、秒；out 为实际高度及径向速度。 */
typedef int32_t (*gamekit_vertical_motion)(void* user,double height_m,double speed_mps,
    double gravity_mps2,double dt_s,double out[2]);
#ifdef __cplusplus
}
#endif
#endif
