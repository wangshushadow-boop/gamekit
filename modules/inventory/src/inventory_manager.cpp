#include "gamekit/inventory/inventory_manager.hpp"
#include <algorithm>
#include <limits>
#include <utility>
#include <type_traits>

namespace gamekit::inventory {
namespace {
using E = InventoryError;
bool identifier(std::string_view id) {
    return !id.empty() && id.size() <= 63 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
    });
}
auto find_item(InventorySnapshot& bag, ItemId id) {
    return std::find_if(bag.items.begin(), bag.items.end(), [id](const auto& i) { return i.id == id; });
}
std::uint64_t weight(std::uint32_t quantity, std::uint32_t unit_weight_g) {
    return std::uint64_t(quantity) * unit_weight_g;
}
}
bool valid_definition(const ItemDefinition& d) {
    return d.schema_version == 1 && identifier(d.id) && !d.name.empty() &&
        identifier(d.category) && d.max_stack > 0 &&
        (d.presentation.asset_id.empty() || identifier(d.presentation.asset_id));
}
InventoryError InventoryManager::register_template(ItemDefinition d) {
    if (!valid_definition(d)) return E::invalid_argument;
    if (definitions_.contains(d.id)) return E::duplicate_definition;
    auto id = d.id;
    definitions_.emplace(std::move(id), std::move(d));
    return E::none;
}
Result<ItemDefinition> InventoryManager::get_definition(std::string_view id) const {
    auto it = definitions_.find(std::string(id));
    if (it == definitions_.end()) return {E::unknown_definition};
    return {E::none, it->second};
}
Result<InventoryId> InventoryManager::create(std::uint32_t max_slots, std::uint64_t max_weight_g) {
    if (!max_slots) return {E::invalid_argument};
    if (!next_inventory_id_) return {E::id_exhausted};
    auto id = next_inventory_id_;
    inventories_.emplace(id, InventorySnapshot{id,max_slots,max_weight_g,0,{}});
    ++next_inventory_id_;
    return {E::none,id};
}
InventoryError InventoryManager::destroy(InventoryId id) {
    if (is_reserved(id) || claimed_.contains(id)) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    if (!it->second.items.empty()) return E::not_empty;
    inventories_.erase(it);
    return E::none;
}
Result<InventorySnapshot> InventoryManager::get_snapshot(InventoryId id) const {
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return {E::invalid_inventory};
    return {E::none,it->second};
}
InventoryError InventoryManager::add(InventoryId id, std::string_view definition_id, std::uint32_t quantity) {
    if (is_reserved(id)) return E::invalid_argument;
    if (!quantity) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    auto def = definitions_.find(std::string(definition_id));
    if (def == definitions_.end()) return E::unknown_definition;
    auto& bag = it->second;
    const auto& d = def->second;
    const auto extra = weight(quantity,d.unit_weight_g);
    if (extra > bag.max_weight_g - bag.weight_g) return E::weight_limit;
    // 先计算需要多少新槽，再修改副本；任何失败均不改变原背包。
    std::uint64_t remaining = quantity;
    for (const auto& item : bag.items) {
        if (item.definition_id == d.id)
            remaining -= std::min<std::uint64_t>(remaining,d.max_stack-item.quantity);
    }
    const auto slots = (remaining + d.max_stack - 1) / d.max_stack;
    if (slots > bag.max_slots - bag.items.size()) return E::slots_full;
    if (slots && (!next_item_id_ || slots-1 > std::numeric_limits<ItemId>::max()-next_item_id_))
        return E::id_exhausted;
    auto next = bag;
    next.items.reserve(next.items.size()+static_cast<std::size_t>(slots));
    remaining = quantity;
    auto next_id = next_item_id_;
    for (auto& item : next.items) {
        if (item.definition_id != d.id) continue;
        auto added = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining,d.max_stack-item.quantity));
        item.quantity += added; remaining -= added;
    }
    while (remaining) {
        auto added = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining,d.max_stack));
        next.items.push_back({next_id++,d.id,added}); remaining -= added;
    }
    next.weight_g += extra;
    bag = std::move(next);
    next_item_id_ = next_id;
    return E::none;
}
InventoryError InventoryManager::remove(InventoryId id, ItemId item_id, std::uint32_t quantity) {
    if (is_reserved(id)) return E::invalid_argument;
    if (!quantity) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    auto& bag = it->second;
    auto item = find_item(bag,item_id);
    if (item == bag.items.end()) return E::invalid_item;
    if (quantity > item->quantity) return E::insufficient_quantity;
    bag.weight_g -= weight(quantity,definitions_.at(item->definition_id).unit_weight_g);
    item->quantity -= quantity;
    if (!item->quantity) bag.items.erase(item);
    return E::none;
}
Result<ItemId> InventoryManager::split(InventoryId id, ItemId item_id, std::uint32_t quantity) {
    if (is_reserved(id)) return {E::invalid_argument};
    if (!quantity) return {E::invalid_argument};
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return {E::invalid_inventory};
    auto& bag = it->second;
    auto item = find_item(bag,item_id);
    if (item == bag.items.end()) return {E::invalid_item};
    if (quantity >= item->quantity) return {E::insufficient_quantity};
    if (bag.items.size() >= bag.max_slots) return {E::slots_full};
    if (!next_item_id_) return {E::id_exhausted};
    const auto index = static_cast<std::size_t>(item-bag.items.begin());
    const auto new_id = next_item_id_;
    // push_back 可能重新分配，因此只保存索引。
    bag.items.push_back({new_id,item->definition_id,quantity});
    bag.items[index].quantity -= quantity;
    ++next_item_id_;
    return {E::none,new_id};
}
InventoryError InventoryManager::merge(InventoryId id, ItemId source_id, ItemId target_id) {
    if (is_reserved(id)) return E::invalid_argument;
    if (source_id == target_id) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    auto& bag = it->second;
    auto source = find_item(bag,source_id), target = find_item(bag,target_id);
    if (source == bag.items.end() || target == bag.items.end()) return E::invalid_item;
    if (source->definition_id != target->definition_id) return E::incompatible_items;
    const auto room = definitions_.at(target->definition_id).max_stack-target->quantity;
    if (!room) return E::slots_full;
    // 尽量合并，剩余数量仍在源堆，重量不变。
    auto moved = std::min(room,source->quantity);
    target->quantity += moved; source->quantity -= moved;
    if (!source->quantity) bag.items.erase(source);
    return E::none;
}
Result<ItemId> InventoryManager::transfer(InventoryId source_id, InventoryId target_id, ItemId item_id, std::uint32_t quantity) {
    if (is_reserved(source_id) || is_reserved(target_id)) return {E::invalid_argument};
    if (!quantity || source_id == target_id) return {E::invalid_argument};
    auto a = inventories_.find(source_id), b = inventories_.find(target_id);
    if (a == inventories_.end() || b == inventories_.end()) return {E::invalid_inventory};
    auto& source = a->second; auto& target = b->second;
    auto item = find_item(source,item_id);
    if (item == source.items.end()) return {E::invalid_item};
    if (quantity > item->quantity) return {E::insufficient_quantity};
    if (target.items.size() >= target.max_slots) return {E::slots_full};
    const auto moved_weight = weight(quantity,definitions_.at(item->definition_id).unit_weight_g);
    if (moved_weight > target.max_weight_g-target.weight_g) return {E::weight_limit};
    const bool whole = quantity == item->quantity;
    if (!whole && !next_item_id_) return {E::id_exhausted};
    const auto moved_id = whole ? item->id : next_item_id_;
    // 完整转移保持实例 ID；部分转移创建新 ID。不自动合并，调用者可显式 merge。
    target.items.push_back({moved_id,item->definition_id,quantity});
    target.weight_g += moved_weight;
    source.weight_g -= moved_weight;
    item->quantity -= quantity;
    if (!item->quantity) source.items.erase(item);
    if (!whole) ++next_item_id_;
    return {E::none,moved_id};
}

InventoryError InventoryManager::claim(InventoryId id) {
    if (!inventories_.contains(id)) return E::invalid_inventory;
    if (is_reserved(id) || !claimed_.insert(id).second) return E::invalid_argument;
    return E::none;
}
void InventoryManager::release_claim(InventoryId id) noexcept { claimed_.erase(id); }
Result<InventoryId> InventoryManager::create_reserved(std::uint32_t slots, std::uint64_t max_weight_g) {
    auto r = create(slots,max_weight_g);
    if (!r) return r;
    try { reserved_.insert(r.value); }
    catch (...) { destroy(r.value); throw; }
    return r;
}
InventoryError InventoryManager::destroy_reserved(InventoryId id) {
    if (!is_reserved(id)) return E::invalid_argument;
    auto it = inventories_.find(id);
    if (it == inventories_.end()) return E::invalid_inventory;
    if (!it->second.items.empty()) return E::not_empty;
    reserved_.erase(id);
    inventories_.erase(it);
    return E::none;
}
InventoryError InventoryManager::exchange_items(InventoryId a, InventoryId b, ItemId from_a, ItemId from_b,
                                               const std::function<bool()>& commit_other) {
    if (a == b || (!from_a && !from_b) || !commit_other) return E::invalid_argument;
    auto ia = inventories_.find(a), ib = inventories_.find(b);
    if (ia == inventories_.end() || ib == inventories_.end()) return E::invalid_inventory;
    auto next_a = ia->second, next_b = ib->second;
    ItemInstance item_a{}, item_b{};
    auto extract = [&](InventorySnapshot& bag, ItemId id, ItemInstance& item) {
        if (!id) return true;
        auto it = find_item(bag,id);
        if (it == bag.items.end()) return false;
        bag.weight_g -= weight(it->quantity,definitions_.at(it->definition_id).unit_weight_g);
        item = std::move(*it);
        bag.items.erase(it);
        return true;
    };
    if (!extract(next_a,from_a,item_a) || !extract(next_b,from_b,item_b)) return E::invalid_item;
    auto insert = [&](InventorySnapshot& bag, ItemInstance& item) {
        if (!item.id) return E::none;
        if (bag.items.size() >= bag.max_slots) return E::slots_full;
        const auto w = weight(item.quantity,definitions_.at(item.definition_id).unit_weight_g);
        if (w > bag.max_weight_g - bag.weight_g) return E::weight_limit;
        bag.items.push_back(std::move(item));
        bag.weight_g += w;
        return E::none;
    };
    auto e = insert(next_a,item_b);
    if (e != E::none) return e;
    e = insert(next_b,item_a);
    if (e != E::none) return e;
    // 所有可能失败的分配和容量检查已结束；回调只提交角色属性。
    static_assert(std::is_nothrow_move_assignable_v<InventorySnapshot>);
    if (!commit_other()) return E::invalid_argument;
    ia->second = std::move(next_a);
    ib->second = std::move(next_b);
    return E::none;
}
InventoryError InventoryManager::transfer_quantity(InventoryId source_id,InventoryId target_id,std::string_view definition_id,
                                                    std::uint32_t quantity,const std::function<bool()>& commit_other) {
    if(!quantity||source_id==target_id||!commit_other||is_reserved(source_id)||is_reserved(target_id))return E::invalid_argument;
    auto a=inventories_.find(source_id),b=inventories_.find(target_id);
    if(a==inventories_.end()||b==inventories_.end())return E::invalid_inventory;
    auto def=definitions_.find(std::string(definition_id));
    if(def==definitions_.end())return E::unknown_definition;
    const auto& d=def->second;
    std::uint64_t available=0;
    for(const auto& item:a->second.items)if(item.definition_id==d.id)available+=item.quantity;
    if(available<quantity)return E::insufficient_quantity;
    const auto w=weight(quantity,d.unit_weight_g);
    if(w>b->second.max_weight_g-b->second.weight_g)return E::weight_limit;
    std::uint64_t remaining=quantity;
    for(const auto& item:b->second.items)if(item.definition_id==d.id)
        remaining-=std::min<std::uint64_t>(remaining,d.max_stack-item.quantity);
    const auto slots=(remaining+d.max_stack-1)/d.max_stack;
    if(slots>b->second.max_slots-b->second.items.size())return E::slots_full;
    if(slots&&(!next_item_id_||slots-1>std::numeric_limits<ItemId>::max()-next_item_id_))return E::id_exhausted;
    auto next_a=a->second,next_b=b->second;
    // 按源堆顺序扣减、合并到目标已有堆；交易商品按数量而非实例身份结算。
    auto left=quantity;
    for(auto& item:next_a.items)if(item.definition_id==d.id){auto n=std::min(left,item.quantity);item.quantity-=n;left-=n;}
    std::erase_if(next_a.items,[](const auto& i){return !i.quantity;});
    next_b.items.reserve(next_b.items.size()+static_cast<std::size_t>(slots));
    left=quantity;
    for(auto& item:next_b.items)if(item.definition_id==d.id){auto n=std::min(left,d.max_stack-item.quantity);item.quantity+=n;left-=n;}
    auto next_id=next_item_id_;
    while(left){auto n=std::min(left,d.max_stack);next_b.items.push_back({next_id++,d.id,n});left-=n;}
    next_a.weight_g-=w;next_b.weight_g+=w;
    static_assert(std::is_nothrow_move_assignable_v<InventorySnapshot>);
    if(!commit_other())return E::invalid_argument;
    a->second=std::move(next_a);b->second=std::move(next_b);next_item_id_=next_id;
    return E::none;
}
}
