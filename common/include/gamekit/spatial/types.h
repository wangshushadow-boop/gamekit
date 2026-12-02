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
#ifdef __cplusplus
}
#endif
#endif
