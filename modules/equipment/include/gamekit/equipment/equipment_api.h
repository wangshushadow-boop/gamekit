#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct gear_context gear_context;
enum { GEAR_OK=0, GEAR_INVALID_ARGUMENT=1, GEAR_NOT_ATTACHED=4, GEAR_ALREADY_ATTACHED=5,
       GEAR_UNKNOWN_DEFINITION=6, GEAR_DUPLICATE_DEFINITION=7, GEAR_INVALID_ITEM=8,
       GEAR_INCOMPATIBLE_SLOT=9, GEAR_SLOT_OCCUPIED=10, GEAR_SLOT_EMPTY=11,
       GEAR_NOT_EMPTY=15, GEAR_PARSE_ERROR=16, GEAR_IO_ERROR=17, GEAR_INTERNAL_ERROR=18 };
gear_context* gear_create(const char* layout_path);
void gear_destroy(gear_context*);
int32_t gear_load(gear_context*,const char* template_path,const char* category);
int32_t gear_attach(gear_context*,uint64_t owner);
int32_t gear_detach(gear_context*,uint64_t owner);
/* item 为零表示卸下，occupied 指定预期原槽位是否已占用。 */
int32_t gear_change(gear_context*,uint64_t owner,uint32_t slot,uint64_t item,const char* definition,uint32_t occupied);
int32_t gear_get(const gear_context*,uint64_t owner,uint32_t slot,uint64_t* item);
#ifdef __cplusplus
}
#endif
