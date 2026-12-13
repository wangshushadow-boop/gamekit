#ifndef GAMEKIT_AI_API_H
#define GAMEKIT_AI_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t ai_error;
enum { AI_OK = 0, AI_INVALID_ARGUMENT = 1 };
enum { AI_VISIBLE=1, AI_REACHABLE=2, AI_ALIVE=4, AI_HOSTILE=8 };
enum { AI_TARGET_ANY, AI_TARGET_NONE, AI_TARGET_PRESENT, AI_TARGET_NEAR, AI_TARGET_FAR };
enum { AI_WEIGHTED=0, AI_NEAREST=1, AI_HIGHEST_THREAT=2 };
typedef struct ai_rule {
    float radius_m,half_angle_deg,distance_weight,threat_weight,priority_weight;
    uint32_t required_flags,excluded_flags;
    uint32_t targeting;
} ai_rule;
/* 距离、夹角、方向由业务提供，支持平面、三维与球面。威胁、优先级为 0..1。 */
typedef struct ai_candidate {
    uint64_t id;
    float distance_m,angle_deg,threat,priority;
    uint32_t flags,reserved;
} ai_candidate;
typedef struct ai_target_result {
    uint64_t id; /* 0 表示无目标 */
    float score;
    uint32_t index; /* UINT32_MAX 表示无目标 */
} ai_target_result;
/* 观测量与有符号权重由宿主提供。 */
typedef struct ai_utility_term { double value, weight; } ai_utility_term;
typedef struct ai_action_option {
    uint32_t action,enabled;
    float score; /* 有限数值，越大越优先 */
    uint32_t reserved;
} ai_action_option;
/* 周期内的半开时段，起点大于终点表示跨周期。 */
typedef struct ai_schedule_window {
    uint64_t start_tick, end_tick;
    uint32_t action;
    float score;
} ai_schedule_window;
/* 临时指令使用绝对刻度，不随周期重复。 */
typedef struct ai_action_override {
    uint64_t start_tick, end_tick;
    uint32_t action;
} ai_action_override;
/* 行为编号和标记由宿主定义。未命中任何规则时返回 0。 */
typedef struct ai_behavior {
    uint32_t action,required_flags,excluded_flags,target;
    float score;
} ai_behavior;
typedef struct ai_decision_input {
    uint32_t candidate_offset,candidate_count;
    uint32_t flags;
    float near_range_m;
} ai_decision_input;
typedef struct ai_intent {
    uint64_t target_id;
    uint32_t action;
    ai_error error;
    float score; /* 目标分数，未选中目标时为 0 */
    uint32_t reserved;
} ai_intent;
typedef struct ai_vec3 { float x,y,z; } ai_vec3;
/* 调用者提供目标切向或世界方向；away=1 反向；零向量合法。 */
typedef struct ai_steering_input { ai_vec3 direction; float speed_mps; uint32_t away; } ai_steering_input;
/* 群体队形：局部平面矩形阵列偏移，第一排 z=0，x 居中。 */
typedef struct ai_formation_input { uint32_t count,columns; float spacing_m; } ai_formation_input;

/* 数组由调用方持有，长度为零时允许空指针。输入和输出缓冲区不得重叠。 */
ai_error ai_calculate_perception(const ai_rule* rule,const ai_candidate* candidates,uint32_t count,uint32_t* out_mask);
ai_error ai_select_target(const ai_rule* rule,const ai_candidate* candidates,uint32_t count,ai_target_result* out);
ai_error ai_score_behavior(const ai_utility_term* terms,uint32_t count,double* out_score);
ai_error ai_choose_action(const ai_action_option* options,uint32_t count,uint32_t* out_action);
ai_error ai_match_schedule(uint64_t period_ticks, const ai_schedule_window* windows, uint32_t count,
                           uint64_t now_tick, const ai_action_override* order, uint32_t* out_action);
ai_error ai_calculate_steering(const ai_steering_input* input,ai_vec3* out_velocity);
ai_error ai_calculate_formation(const ai_formation_input* input,ai_vec3* out_offsets,uint32_t capacity);
/* 批量共享参数无效时保留全部输出，单行错误记录于对应的 ai_intent.error。 */
ai_error ai_decide(const ai_rule* rule,const ai_decision_input* input,const ai_candidate* candidates,uint32_t candidate_count,const ai_behavior* behaviors,uint32_t behavior_count,ai_intent* out);
ai_error ai_decide_batch(const ai_rule* rule,const ai_decision_input* inputs,uint32_t count,const ai_candidate* candidates,uint32_t candidate_count,const ai_behavior* behaviors,uint32_t behavior_count,ai_intent* out);
#ifdef __cplusplus
}
#endif
#endif
