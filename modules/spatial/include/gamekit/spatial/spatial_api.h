#ifndef GAMEKIT_SPATIAL_API_H
#define GAMEKIT_SPATIAL_API_H

#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t spatial_error;
enum { SPATIAL_OK = 0, SPATIAL_INVALID_ARGUMENT = 1 };
enum { SPATIAL_TARGET_CIRCLE = 0, SPATIAL_TARGET_SECTOR = 1 };

/* XZ 平面按米计。圆形忽略方向，扇形允许未归一化的非零方向。 */
typedef struct spatial_target_query {
    uint32_t shape;
    float origin_x, origin_z, forward_x, forward_z, radius_m, half_angle_deg;
} spatial_target_query;

typedef struct spatial_target_candidate {
    uint64_t id;
    float x, z;
} spatial_target_candidate;

/* 输出与候选顺序一致的 0/1 掩码。输入输出不可重叠，参数错误时保留输出。 */
spatial_error spatial_query_targets(const spatial_target_query* query, const spatial_target_candidate* candidates,
                                    uint32_t count, uint32_t* out_mask);

#ifdef __cplusplus
}
#endif
#endif
