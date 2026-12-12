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
typedef struct gear_slot {
    const char* name;
    const char* const* categories;
    uint32_t category_count;
} gear_slot;
enum { GEAR_ADD, GEAR_MULTIPLY };
typedef struct gear_modifier {
    const char* attribute;
    uint32_t operation;
    float value;
} gear_modifier;
typedef struct gear_definition {
    const char* id;
    const char* item_definition_id;
    const char* slot;
    const gear_modifier* modifiers;
    uint32_t modifier_count;
} gear_definition;

/* 字符串和数组只在调用期间借用。 */
gear_context* gear_create(void);
void gear_destroy(gear_context*);
int32_t gear_configure(gear_context*, const gear_slot* slots, uint32_t count);
int32_t gear_register_template(gear_context*, const gear_definition*, const char* category);
int32_t gear_attach(gear_context*, uint64_t owner);
int32_t gear_detach(gear_context*, uint64_t owner);
int32_t gear_equip(gear_context*, uint64_t owner, uint32_t slot, uint64_t item, const char* item_definition_id);
int32_t gear_swap(gear_context*, uint64_t owner, uint32_t slot, uint64_t item, const char* item_definition_id);
int32_t gear_unequip(gear_context*, uint64_t owner, uint32_t slot);
int32_t gear_get(const gear_context*, uint64_t owner, uint32_t slot, uint64_t* item);
#ifdef __cplusplus
}
#endif
