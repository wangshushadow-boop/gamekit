#ifndef GAMEKIT_EQUIPMENT_API_H
#define GAMEKIT_EQUIPMENT_API_H
#include <stdint.h>
#include "gamekit/character/character_api.h"
#include "gamekit/inventory/inventory_api.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct equipment_context equipment_context;
typedef int32_t equipment_error;
enum {
    EQUIPMENT_OK=0, EQUIPMENT_INVALID_ARGUMENT=1, EQUIPMENT_INVALID_CHARACTER=2,
    EQUIPMENT_INVALID_INVENTORY=3, EQUIPMENT_NOT_ATTACHED=4, EQUIPMENT_ALREADY_ATTACHED=5,
    EQUIPMENT_UNKNOWN_DEFINITION=6, EQUIPMENT_DUPLICATE_DEFINITION=7, EQUIPMENT_INVALID_ITEM=8,
    EQUIPMENT_INCOMPATIBLE_SLOT=9, EQUIPMENT_SLOT_OCCUPIED=10, EQUIPMENT_SLOT_EMPTY=11,
    EQUIPMENT_SLOTS_FULL=12, EQUIPMENT_WEIGHT_LIMIT=13, EQUIPMENT_CHARACTER_REJECTED=14,
    EQUIPMENT_NOT_EMPTY=15, EQUIPMENT_PARSE_ERROR=16, EQUIPMENT_IO_ERROR=17, EQUIPMENT_INTERNAL_ERROR=18
};
enum {
    EQUIPMENT_MAIN_HAND=0, EQUIPMENT_OFF_HAND=1, EQUIPMENT_HEAD=2,
    EQUIPMENT_CHEST=3, EQUIPMENT_LEGS=4, EQUIPMENT_FEET=5, EQUIPMENT_RING=6, EQUIPMENT_SLOT_COUNT=7
};
typedef struct equipment_loadout {
    character_id character_id_value;
    inventory_id inventory_id_value;
    inventory_item_id items[EQUIPMENT_SLOT_COUNT]; /* 0 表示空槽 */
} equipment_loadout;
/* 借用现有 Context，二者必须比装备 Context 活得更久；每组仅一个装备管理器。 */
equipment_context* equipment_create_context(character_context* characters, inventory_context* inventories);
equipment_error equipment_destroy_context(equipment_context* context); /* 仍有绑定时拒绝销毁 */
equipment_error equipment_load_template(equipment_context* context,const char* path);
equipment_error equipment_attach(equipment_context* context,character_id character,inventory_id inventory);
equipment_error equipment_detach(equipment_context* context,character_id character);
equipment_error equipment_equip(equipment_context* context,character_id character,uint32_t slot,inventory_item_id item);
equipment_error equipment_unequip(equipment_context* context,character_id character,uint32_t slot);
equipment_error equipment_swap(equipment_context* context,character_id character,uint32_t slot,inventory_item_id item);
uint32_t equipment_get_loadout_stride(void);
equipment_error equipment_get_loadout(const equipment_context* context,character_id character,equipment_loadout* out);
#ifdef __cplusplus
}
#endif
#endif
