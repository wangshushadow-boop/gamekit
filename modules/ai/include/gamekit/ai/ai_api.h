#ifndef GAMEKIT_AI_API_H
#define GAMEKIT_AI_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ai_context ai_context;
typedef int32_t ai_error;
enum { AI_OK=0, AI_INVALID_ARGUMENT=1, AI_UNKNOWN_TEMPLATE=2, AI_DUPLICATE_TEMPLATE=3,
       AI_PARSE_ERROR=4, AI_IO_ERROR=5, AI_INTERNAL_ERROR=6 };
enum { AI_VISIBLE=1, AI_REACHABLE=2, AI_ALIVE=4, AI_HOSTILE=8 };
enum { AI_IDLE=0, AI_MOVE=1, AI_ATTACK=2, AI_RETREAT=3, AI_INTERACT=4 };
enum { AI_WEIGHTED=0, AI_NEAREST=1, AI_HIGHEST_THREAT=2 };
typedef struct ai_rule {
    float radius_m,half_angle_deg,distance_weight,threat_weight,priority_weight;
    uint32_t required_flags,excluded_flags;
    uint32_t targeting;
    float idle_score,move_score,attack_score,retreat_score;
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
typedef struct ai_action_option {
    uint32_t action,enabled;
    float score; /* 有限数值，越大越优先 */
    uint32_t reserved;
} ai_action_option;
typedef struct ai_decision_input {
    uint32_t candidate_offset,candidate_count;
    float health_ratio,retreat_health_ratio,attack_range_m;
    uint32_t can_attack;
} ai_decision_input;
typedef struct ai_intent {
    uint64_t target_id;
    uint32_t action;
    ai_error error;
    float score;
    uint32_t reserved;
} ai_intent;
typedef struct ai_vec3 { float x,y,z; } ai_vec3;
/* 调用者提供目标切向或世界方向；away=1 反向；零向量合法。 */
typedef struct ai_steering_input { ai_vec3 direction; float speed_mps; uint32_t away; } ai_steering_input;
/* 群体队形：局部平面矩形阵列偏移，第一排 z=0，x 居中。 */
typedef struct ai_formation_input { uint32_t count,columns; float spacing_m; } ai_formation_input;

ai_context* ai_create_context(void);
void ai_destroy_context(ai_context* context);
ai_error ai_load_template(ai_context* context,const char* path);
ai_error ai_get_rule(const ai_context* context,const char* id,ai_rule* out);
ai_error ai_calculate_perception(const ai_rule* rule,const ai_candidate* candidates,uint32_t count,uint32_t* out_mask);
ai_error ai_select_target(const ai_rule* rule,const ai_candidate* candidates,uint32_t count,ai_target_result* out);
ai_error ai_choose_action(const ai_action_option* options,uint32_t count,uint32_t* out_action);
ai_error ai_calculate_steering(const ai_steering_input* input,ai_vec3* out_velocity);
ai_error ai_calculate_formation(const ai_formation_input* input,ai_vec3* out_offsets,uint32_t capacity);
/* 简单可选默认策略：低血量撤退，否则追击/攻击；不保存行为状态。 */
ai_error ai_decide(const ai_rule* rule,const ai_decision_input* input,const ai_candidate* candidates,uint32_t candidate_count,ai_intent* out);
ai_error ai_decide_batch(const ai_rule* rule,const ai_decision_input* inputs,uint32_t count,const ai_candidate* candidates,uint32_t candidate_count,ai_intent* out);
#ifdef __cplusplus
}
#endif
#endif
