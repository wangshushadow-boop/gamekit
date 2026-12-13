#ifndef GAMEKIT_INVENTORY_API_H
#define GAMEKIT_INVENTORY_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct inventory_context inventory_context;
typedef uint64_t inventory_id;
typedef uint64_t inventory_item_id;
typedef int32_t inventory_error;
enum {
    INVENTORY_OK=0, INVENTORY_INVALID_ARGUMENT=1, INVENTORY_UNKNOWN_DEFINITION=2,
    INVENTORY_DUPLICATE_DEFINITION=3, INVENTORY_INVALID_INVENTORY=4,
    INVENTORY_INVALID_ITEM=5, INVENTORY_INSUFFICIENT_QUANTITY=6,
    INVENTORY_SLOTS_FULL=7, INVENTORY_WEIGHT_LIMIT=8, INVENTORY_INCOMPATIBLE_ITEMS=9,
    INVENTORY_ID_EXHAUSTED=10, INVENTORY_NOT_EMPTY=11, INVENTORY_PARSE_ERROR=12,
    INVENTORY_IO_ERROR=13, INVENTORY_BUFFER_TOO_SMALL=14, INVENTORY_INTERNAL_ERROR=15
};
// 固定布局；字符串以 NUL 结尾，数值使用固定宽度。
typedef struct inventory_info {
    inventory_id id;
    uint64_t max_weight_g, weight_g;
    uint32_t max_slots, used_slots;
} inventory_info;
typedef struct inventory_item_snapshot {
    inventory_item_id id;
    uint32_t quantity, max_stack, unit_weight_g, slot_index;
    char definition_id[64];
} inventory_item_snapshot;

inventory_context* inventory_create_context(void);
void inventory_destroy_context(inventory_context* context);
inventory_error inventory_register_template(inventory_context* context, const char* id, const char* name,
                                            const char* category, uint32_t max_stack, uint32_t unit_weight_g);
inventory_error inventory_create(inventory_context* context, uint32_t max_slots, uint64_t max_weight_g, inventory_id* out_id);
inventory_error inventory_destroy(inventory_context* context, inventory_id id);
inventory_error inventory_get_info(const inventory_context* context, inventory_id id, inventory_info* out_info);
uint32_t inventory_get_item_stride(void);
// 调用者分配缓冲区；不足时不写入，实际数量通过 get_info 获取。
inventory_error inventory_get_items(const inventory_context* context, inventory_id id, uint32_t capacity, inventory_item_snapshot* out_items);
inventory_error inventory_move_item(inventory_context*,inventory_id source,inventory_item_id item,inventory_id target,uint32_t slot);
inventory_error inventory_add(inventory_context* context, inventory_id id, const char* definition_id, uint32_t quantity);
inventory_error inventory_remove(inventory_context* context, inventory_id id, inventory_item_id item_id, uint32_t quantity);
inventory_error inventory_split(inventory_context* context, inventory_id id, inventory_item_id item_id, uint32_t quantity, inventory_item_id* out_id);
inventory_error inventory_merge(inventory_context* context, inventory_id id, inventory_item_id source_id, inventory_item_id target_id);
inventory_error inventory_transfer(inventory_context* context, inventory_id source_id, inventory_id target_id, inventory_item_id item_id, uint32_t quantity, inventory_item_id* out_id);
#ifdef __cplusplus
}
// C++ 组合模块借用现有 Context 的管理器；Context 必须仍然存活。
namespace gamekit::inventory {
class InventoryManager;
InventoryManager* context_manager(::inventory_context* context) noexcept;
}
#endif
#endif
