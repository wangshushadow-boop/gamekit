#ifndef GAMEKIT_COMBAT_YAML_API_H
#define GAMEKIT_COMBAT_YAML_API_H

#include "combat_api.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct combat_context combat_context;
enum {
    COMBAT_UNKNOWN_TEMPLATE = 2, COMBAT_DUPLICATE_TEMPLATE = 3,
    COMBAT_PARSE_ERROR = 4, COMBAT_IO_ERROR = 5, COMBAT_INTERNAL_ERROR = 7
};

/* Context 只拥有不可变规则模板。加载期间串行调用；规则值取出后无需 Context。 */
combat_context* combat_create_context(void);
void combat_destroy_context(combat_context* context);
combat_error combat_load_template(combat_context* context,const char* path);
combat_error combat_get_rule(const combat_context* context,const char* id,combat_rule* out_rule);

#ifdef __cplusplus
}
#endif
#endif
