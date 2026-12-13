#ifndef GAMEKIT_AI_YAML_API_H
#define GAMEKIT_AI_YAML_API_H

#include "ai_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ai_context ai_context;
enum {
    AI_UNKNOWN_TEMPLATE = 2, AI_DUPLICATE_TEMPLATE = 3,
    AI_PARSE_ERROR = 4, AI_IO_ERROR = 5, AI_INTERNAL_ERROR = 6
};

ai_context* ai_create_context(void);
void ai_destroy_context(ai_context* context);
ai_error ai_load_template(ai_context* context, const char* path);
ai_error ai_get_rule(const ai_context* context, const char* id, ai_rule* out);
/* 行为表为只读借用，销毁 context 前须结束使用。 */
ai_error ai_get_behaviors(const ai_context* context, const char* id, const ai_behavior** data, uint32_t* count);
/* 时段表的借用期限与行为表相同。 */
ai_error ai_get_schedule(const ai_context* context, const char* id, uint64_t* period_ticks,
                         const ai_schedule_window** windows, uint32_t* count);

#ifdef __cplusplus
}
#endif
#endif
