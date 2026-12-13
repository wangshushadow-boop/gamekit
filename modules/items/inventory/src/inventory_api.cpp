#include "gamekit/inventory/inventory_api.h"
#include "gamekit/inventory/inventory_manager.hpp"
#ifdef GAMEKIT_INVENTORY_YAML
#include "gamekit/inventory/inventory_yaml_api.h"
#include "gamekit/inventory/template_loader.hpp"
#endif
#include <algorithm>
#include <cstddef>
#include <utility>
using namespace gamekit::inventory;
struct inventory_context { InventoryManager manager; };
static_assert(sizeof(inventory_info)==32);
static_assert(sizeof(inventory_item_snapshot)==88);
static_assert(offsetof(inventory_item_snapshot,definition_id)==24);
namespace {
inventory_error code(InventoryError e) {
    switch(e) {
        case InventoryError::none: return INVENTORY_OK;
        case InventoryError::invalid_argument: return INVENTORY_INVALID_ARGUMENT;
        case InventoryError::unknown_definition: return INVENTORY_UNKNOWN_DEFINITION;
        case InventoryError::duplicate_definition: return INVENTORY_DUPLICATE_DEFINITION;
        case InventoryError::invalid_inventory: return INVENTORY_INVALID_INVENTORY;
        case InventoryError::invalid_item: return INVENTORY_INVALID_ITEM;
        case InventoryError::insufficient_quantity: return INVENTORY_INSUFFICIENT_QUANTITY;
        case InventoryError::slots_full: return INVENTORY_SLOTS_FULL;
        case InventoryError::weight_limit: return INVENTORY_WEIGHT_LIMIT;
        case InventoryError::incompatible_items: return INVENTORY_INCOMPATIBLE_ITEMS;
        case InventoryError::id_exhausted: return INVENTORY_ID_EXHAUSTED;
        case InventoryError::not_empty: return INVENTORY_NOT_EMPTY;
        case InventoryError::parse_error: return INVENTORY_PARSE_ERROR;
        case InventoryError::io_error: return INVENTORY_IO_ERROR;
    }
    return INVENTORY_INTERNAL_ERROR;
}
template<class F> inventory_error guard(F&& f) {
    try { return f(); } catch (...) { return INVENTORY_INTERNAL_ERROR; }
}
}
extern "C" {
inventory_context* inventory_create_context(void) {
    try { return new inventory_context; } catch (...) { return nullptr; }
}
void inventory_destroy_context(inventory_context* c) { delete c; }
inventory_error inventory_register_template(inventory_context* c, const char* id, const char* name,
                                            const char* category, uint32_t max_stack, uint32_t unit_weight_g) {
    if (!c || !id || !name || !category) return INVENTORY_INVALID_ARGUMENT;
    return guard([&] {
        return code(c->manager.register_template({1, id, name, category, max_stack, unit_weight_g}));
    });
}
#ifdef GAMEKIT_INVENTORY_YAML
inventory_error inventory_load_template(inventory_context* c,const char* path) {
    if (!c || !path || !*path) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{auto r=load_template(std::filesystem::u8path(path)); return r?code(c->manager.register_template(std::move(r.value))):code(r.error);});
}
#endif
inventory_error inventory_create(inventory_context* c,uint32_t slots,uint64_t weight,inventory_id* out) {
    if (!c || !out) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{auto r=c->manager.create(slots,weight); if(r)*out=r.value; return code(r.error);});
}
inventory_error inventory_destroy(inventory_context* c,inventory_id id) {
    if (!c) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.destroy(id));});
}
inventory_error inventory_get_info(const inventory_context* c,inventory_id id,inventory_info* out) {
    if (!c || !out) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{auto r=c->manager.get_snapshot(id); if(!r)return code(r.error);
        const auto& s=r.value; *out={s.id,s.max_weight_g,s.weight_g,s.max_slots,static_cast<uint32_t>(s.items.size())};
        return static_cast<inventory_error>(INVENTORY_OK);});
}
uint32_t inventory_get_item_stride(void) { return sizeof(inventory_item_snapshot); }
inventory_error inventory_get_items(const inventory_context* c,inventory_id id,uint32_t capacity,inventory_item_snapshot* out) {
    if (!c || (capacity && !out)) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]()->inventory_error {
        auto r=c->manager.get_snapshot(id);
        if(!r)return code(r.error);
        if(r.value.items.size()>capacity)return INVENTORY_BUFFER_TOO_SMALL;
        // 先构建完整值快照，成功后一次写入调用方缓冲区。
        std::vector<inventory_item_snapshot> rows;
        rows.reserve(r.value.items.size());
        for(const auto& i:r.value.items) {
            auto d=c->manager.get_definition(i.definition_id);
            if(!d)return code(d.error);
            inventory_item_snapshot row{};
            row.id=i.id; row.slot_index=i.slot_index; row.quantity=i.quantity; row.max_stack=d.value.max_stack; row.unit_weight_g=d.value.unit_weight_g;
            std::copy(i.definition_id.begin(),i.definition_id.end(),row.definition_id);
            rows.push_back(row);
        }
        if(!rows.empty())std::copy(rows.begin(),rows.end(),out);
        return INVENTORY_OK;
    });
}
inventory_error inventory_move_item(inventory_context* c,inventory_id source,inventory_item_id item,inventory_id target,uint32_t slot){
    if(!c)return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.move_item(source,item,target,slot));});
}
inventory_error inventory_add(inventory_context* c,inventory_id id,const char* definition_id,uint32_t quantity) {
    if (!c || !definition_id) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.add(id,definition_id,quantity));});
}
inventory_error inventory_remove(inventory_context* c,inventory_id id,inventory_item_id item,uint32_t quantity) {
    if (!c) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.remove(id,item,quantity));});
}
inventory_error inventory_split(inventory_context* c,inventory_id id,inventory_item_id item,uint32_t quantity,inventory_item_id* out) {
    if (!c || !out) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{auto r=c->manager.split(id,item,quantity); if(r)*out=r.value; return code(r.error);});
}
inventory_error inventory_merge(inventory_context* c,inventory_id id,inventory_item_id source,inventory_item_id target) {
    if (!c) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{return code(c->manager.merge(id,source,target));});
}
inventory_error inventory_transfer(inventory_context* c,inventory_id source,inventory_id target,inventory_item_id item,uint32_t quantity,inventory_item_id* out) {
    if (!c || !out) return INVENTORY_INVALID_ARGUMENT;
    return guard([&]{auto r=c->manager.transfer(source,target,item,quantity); if(r)*out=r.value; return code(r.error);});
}
}

namespace gamekit::inventory {
InventoryManager* context_manager(::inventory_context* context) noexcept {
    return context ? &context->manager : nullptr;
}
}
