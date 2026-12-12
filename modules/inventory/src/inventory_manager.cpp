#include "gamekit/inventory/inventory_manager.hpp"
#include <algorithm>
#include <limits>
#include <utility>
#include <type_traits>

namespace gamekit::inventory {
bool ItemIdSequence::initialize(ItemId first)noexcept{
    ItemId initial=1;
    return first&&first<=limit+1&&next_.compare_exchange_strong(initial,first,std::memory_order_relaxed);
}
ItemId ItemIdSequence::reserve(ItemId count)noexcept{
    auto first=next();
    if(!count)return first;
    do{
        if(count>limit+1-first)return 0;
    }while(!next_.compare_exchange_weak(first,first+count,std::memory_order_relaxed));
    return first;
}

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
auto find_slot(InventorySnapshot& bag,std::uint32_t slot) {
    return std::find_if(bag.items.begin(),bag.items.end(),[slot](const auto& i){return i.slot_index==slot;});
}
std::uint32_t free_slot(InventorySnapshot& bag){
    // 第一个空格；只扫描实际存在的实例，不按容量分配巨型数组。
    for(std::uint32_t slot=0;slot<bag.max_slots;++slot)
        if(find_slot(bag,slot)==bag.items.end())return slot;
    return UINT32_MAX;
}
std::uint64_t weight(std::uint32_t quantity, std::uint32_t unit_weight_g) {
    return std::uint64_t(quantity) * unit_weight_g;
}
}
bool valid_definition(const ItemDefinition& d) {
    return d.schema_version == 1 && identifier(d.id) && !d.name.empty() &&
        identifier(d.category) && d.max_stack > 0;
}
InventoryManager::Snapshot InventoryManager::capture()const{
    return {inventories_,reserved_,claimed_,next_inventory_id_,next_item_id()};
}
bool InventoryManager::restore(Snapshot snapshot,InventoryError* error){
    const auto finish=[error](InventoryError code){
        if(error)*error=code;
        return code==E::none;
    };
    if(!inventories_.empty()||next_inventory_id_!=1||!snapshot.next_item||
       snapshot.next_item>max_item_id+1)return finish(E::invalid_argument);
    std::unordered_set<ItemId> seen;
    for(auto id:snapshot.reserved)
        if(!snapshot.containers.contains(id)||snapshot.claimed.contains(id))return finish(E::invalid_inventory);
    for(auto id:snapshot.claimed)if(!snapshot.containers.contains(id))return finish(E::invalid_inventory);
    for(const auto& [id,bag]:snapshot.containers){
        if(!id||bag.id!=id||!bag.max_slots||(snapshot.next_container&&id>=snapshot.next_container))
            return finish(E::invalid_inventory);
        std::unordered_set<uint32_t> slots;
        uint64_t total=0;
        for(const auto& item:bag.items){
            const auto d=definitions_.find(item.definition_id);
            if(d==definitions_.end())return finish(E::unknown_definition);
            if(!item.id||item.id>=snapshot.next_item||!seen.emplace(item.id).second||
               item.slot_index>=bag.max_slots||!slots.emplace(item.slot_index).second||
               !item.quantity||item.quantity>d->second.max_stack)return finish(E::invalid_item);
            auto amount=weight(item.quantity,d->second.unit_weight_g);
            if(amount>bag.max_weight_g-total)return finish(E::weight_limit);
            total+=amount;
        }
        if(total!=bag.weight_g)return finish(E::invalid_argument);
    }
    if(ids_.use_count()==1){
        if(!ids_->initialize(snapshot.next_item)&&next_item_id()!=snapshot.next_item)return finish(E::invalid_argument);
    }else if(next_item_id()<snapshot.next_item)return finish(E::invalid_argument);
    inventories_.swap(snapshot.containers);
    reserved_.swap(snapshot.reserved);
    claimed_.swap(snapshot.claimed);
    next_inventory_id_=snapshot.next_container;
    return finish(E::none);
}
InventoryError InventoryManager::register_template(ItemDefinition d) {
    if (!valid_definition(d)) return E::invalid_argument;
    if (definitions_.contains(d.id)) return E::duplicate_definition;
    auto id = d.id;
    definitions_.emplace(std::move(id), std::move(d));
    return E::none;
}
InventoryError InventoryManager::replace_template(ItemDefinition d,bool validate_only){
    auto it=definitions_.find(d.id);
    if(!valid_definition(d)||it==definitions_.end()||d.category!=it->second.category)return E::invalid_argument;
    std::vector<std::pair<InventoryId,uint64_t>> weights;
    for(const auto& [id,bag]:inventories_){
        uint64_t total=0;
        for(const auto& item:bag.items){
            const auto& def=item.definition_id==d.id?d:definitions_.at(item.definition_id);
            if(item.quantity>def.max_stack)return E::incompatible_items;
            const auto amount=weight(item.quantity,def.unit_weight_g);
            if(amount>bag.max_weight_g-total)return E::weight_limit;
            total+=amount;
        }
        weights.emplace_back(id,total);
    }
    if(!validate_only){
        it->second=std::move(d);
        for(const auto& [id,total]:weights)inventories_.at(id).weight_g=total;
    }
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

    auto next = bag;
    next.items.reserve(next.items.size()+static_cast<std::size_t>(slots));
    remaining = quantity;
    auto next_id=ids_->reserve(slots);
    if(!next_id)return E::id_exhausted;
    for (auto& item : next.items) {
        if (item.definition_id != d.id) continue;
        auto added = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining,d.max_stack-item.quantity));
        item.quantity += added; remaining -= added;
    }
    while (remaining) {
        auto added = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining,d.max_stack));
        next.items.push_back({next_id++,d.id,added,free_slot(next)}); remaining -= added;
    }
    next.weight_g += extra;
    bag = std::move(next);
    return E::none;
}
InventoryError InventoryManager::add_at(InventoryId id,std::string_view definition_id,std::uint32_t quantity,std::uint32_t slot){
    return insert_at(id,0,definition_id,quantity,slot);
}
bool InventoryManager::contains_item(ItemId item)const noexcept{
    for(const auto& [container,bag]:inventories_)
        for(const auto& row:bag.items)if(row.id==item)return true;
    return false;
}
InventoryError InventoryManager::restore_at(InventoryId id,ItemId item,std::string_view definition_id,std::uint32_t quantity,std::uint32_t slot){
    if(!item||item>=next_item_id()||contains_item(item))return E::invalid_item;
    return insert_at(id,item,definition_id,quantity,slot);
}
InventoryError InventoryManager::insert_at(InventoryId id,ItemId item,std::string_view definition_id,std::uint32_t quantity,std::uint32_t slot){
    if(is_reserved(id)||!quantity)return E::invalid_argument;
    auto it=inventories_.find(id);if(it==inventories_.end())return E::invalid_inventory;
    auto d=definitions_.find(std::string(definition_id));if(d==definitions_.end())return E::unknown_definition;
    auto& bag=it->second;
    if(quantity>d->second.max_stack||slot>=bag.max_slots)return E::invalid_argument;
    if(find_slot(bag,slot)!=bag.items.end())return E::slots_full;
    const auto w=weight(quantity,d->second.unit_weight_g);
    if(w>bag.max_weight_g-bag.weight_g)return E::weight_limit;
    if(!item&&!(item=ids_->reserve(1)))return E::id_exhausted;
    bag.items.push_back({item,d->second.id,quantity,slot});
    bag.weight_g+=w;return E::none;
}
InventoryError InventoryManager::move_item(InventoryId source,ItemId id,InventoryId target,std::uint32_t slot){
    if(is_reserved(source)||is_reserved(target))return E::invalid_argument;
    auto ia=inventories_.find(source),ib=inventories_.find(target);
    if(ia==inventories_.end()||ib==inventories_.end())return E::invalid_inventory;
    auto& a=ia->second;auto& b=ib->second;
    auto from=find_item(a,id);if(from==a.items.end())return E::invalid_item;
    if(slot==UINT32_MAX)slot=free_slot(b);
    if(slot>=b.max_slots)return E::slots_full;
    auto to=find_slot(b,slot);
    if(source==target&&to==from)return E::none;
    if(to!=b.items.end()&&to->definition_id==from->definition_id){
        const auto& d=definitions_.at(from->definition_id);
        const auto moved=std::min(from->quantity,d.max_stack-to->quantity);
        if(moved){
            const auto w=weight(moved,d.unit_weight_g);
            if(source!=target&&w>b.max_weight_g-b.weight_g)return E::weight_limit;
            to->quantity+=moved;from->quantity-=moved;
            if(source!=target){a.weight_g-=w;b.weight_g+=w;}
            if(!from->quantity)a.items.erase(from);
            return E::none;
        }
        // 同种可堆叠物品目标堆已满，不交换两个堆的身份。
        if(d.max_stack>1)return E::slots_full;
    }
    // 同容器只变更格号；跨容器由已有原子交换负责重量、容量及唯一归属。
    if(source==target){
        if(to!=b.items.end())std::swap(from->slot_index,to->slot_index);
        else from->slot_index=slot;
        return E::none;
    }
    return exchange_items(source,target,id,to==b.items.end()?0:to->id,[]{return true;},from->slot_index,slot);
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
    const auto new_id=ids_->reserve(1);
    if(!new_id)return {E::id_exhausted};
    const auto index = static_cast<std::size_t>(item-bag.items.begin());
    // push_back 可能重新分配，因此只保存索引。
    bag.items.push_back({new_id,item->definition_id,quantity,free_slot(bag)});
    bag.items[index].quantity -= quantity;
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
    const auto moved_id=whole?item->id:ids_->reserve(1);
    if(!moved_id)return {E::id_exhausted};
    // 完整转移保持实例 ID；部分转移创建新 ID。不自动合并，调用者可显式 merge。
    target.items.push_back({moved_id,item->definition_id,quantity,free_slot(target)});
    target.weight_g += moved_weight;
    source.weight_g -= moved_weight;
    item->quantity -= quantity;
    if (!item->quantity) source.items.erase(item);
    return {E::none,moved_id};
}

InventoryError InventoryManager::apply_batch(std::span<const Debit> debits,std::span<const Credit> credits,
    const std::function<bool()>& commit_other){
    if((debits.empty()&&credits.empty())||!commit_other)return E::invalid_argument;
    // 只复制本次事务涉及的容器及其模板，不能复制整个在线世界的库存。
    InventoryManager candidate;
    const auto first=next_item_id();
    candidate.ids_->initialize(first);
    auto prepare=[&](InventoryId id){
        if(is_reserved(id))return E::invalid_argument;
        const auto it=inventories_.find(id);
        if(it==inventories_.end())return E::invalid_inventory;
        if(candidate.inventories_.contains(id))return E::none;
        candidate.inventories_.emplace(id,it->second);
        for(const auto& row:it->second.items)
            candidate.definitions_.try_emplace(row.definition_id,definitions_.at(row.definition_id));
        return E::none;
    };
    for(const auto& d:debits){
        const auto rc=prepare(d.bag);if(rc!=E::none)return rc;
        const auto error=candidate.remove(d.bag,d.item,d.quantity);if(error!=E::none)return error;
    }
    for(const auto& c:credits){
        const auto rc=prepare(c.bag);if(rc!=E::none)return rc;
        const auto definition=definitions_.find(std::string(c.definition));
        if(definition==definitions_.end())return E::unknown_definition;
        candidate.definitions_.try_emplace(definition->first,definition->second);
        const auto error=candidate.add(c.bag,c.definition,c.quantity);if(error!=E::none)return error;
    }
    static_assert(std::is_nothrow_move_assignable_v<InventorySnapshot>);
    // 候选验证通过后再预留连续编号。并发场景可能已经发号，只重定位新堆。
    // 外部提交拒绝时可留下编号空洞，不能回退其他场景的水位。
    const auto assigned=ids_->reserve(candidate.next_item_id()-first);
    if(!assigned)return E::id_exhausted;
    if(assigned!=first)for(auto& [id,bag]:candidate.inventories_)
        for(auto& item:bag.items)if(item.id>=first)item.id+=assigned-first;
    if(!commit_other())return E::invalid_argument;
    for(auto& [id,bag]:candidate.inventories_)inventories_.at(id)=std::move(bag);
    return E::none;
}
InventoryError InventoryManager::transfer_stack(InventoryId source,InventoryId target,ItemId id,std::uint32_t quantity){
    if(source==target||!quantity)return E::invalid_argument;
    const auto it=inventories_.find(source);if(it==inventories_.end())return E::invalid_inventory;
    const auto item=find_item(it->second,id);if(item==it->second.items.end())return E::invalid_item;
    const Debit debit{source,id,quantity};const Credit credit{target,item->definition_id,quantity};
    return apply_batch(std::span(&debit,1),std::span(&credit,1));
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
                                               const std::function<bool()>& commit_other,std::uint32_t target_a,std::uint32_t target_b) {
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
    auto insert = [&](InventorySnapshot& bag, ItemInstance& item,std::uint32_t requested,std::uint32_t vacated) {
        if (!item.id) return E::none;
        if (bag.items.size() >= bag.max_slots) return E::slots_full;
        const auto w = weight(item.quantity,definitions_.at(item.definition_id).unit_weight_g);
        if (w > bag.max_weight_g - bag.weight_g) return E::weight_limit;
        const auto slot=requested!=UINT32_MAX?requested:vacated!=UINT32_MAX?vacated:free_slot(bag);
        if(slot>=bag.max_slots||find_slot(bag,slot)!=bag.items.end())return E::slots_full;
        item.slot_index=slot;
        bag.items.push_back(std::move(item));
        bag.weight_g += w;
        return E::none;
    };
    // insert 会覆盖移动物品的格号；先保留两个原始位置。
    const auto vacated_a=from_a?item_a.slot_index:UINT32_MAX;
    const auto vacated_b=from_b?item_b.slot_index:UINT32_MAX;
    auto e = insert(next_a,item_b,target_a,vacated_a);
    if (e != E::none) return e;
    e = insert(next_b,item_a,target_b,vacated_b);
    if (e != E::none) return e;
    // 所有可能失败的分配和容量检查已结束；回调只提交角色属性。
    static_assert(std::is_nothrow_move_assignable_v<InventorySnapshot>);
    if (!commit_other()) return E::invalid_argument;
    ia->second = std::move(next_a);
    ib->second = std::move(next_b);
    return E::none;
}
InventoryError InventoryManager::transfer_quantity(InventoryId source,InventoryId target,std::string_view definition,
    std::uint32_t quantity,const std::function<bool()>& commit_other){
    if(source==target||!quantity)return E::invalid_argument;
    const auto it=inventories_.find(source);if(it==inventories_.end())return E::invalid_inventory;
    std::vector<Debit> debits;auto left=quantity;
    for(const auto& row:it->second.items)if(row.definition_id==definition&&left){
        const auto n=std::min(left,row.quantity);debits.push_back({source,row.id,n});left-=n;
    }
    if(left)return E::insufficient_quantity;
    const Credit credit{target,definition,quantity};
    return apply_batch(debits,std::span(&credit,1),commit_other);
}

}
