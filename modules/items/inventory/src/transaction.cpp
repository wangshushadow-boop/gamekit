#include "gamekit/inventory/inventory_manager.hpp"
#include "container_ops.hpp"
#include <algorithm>
#include <map>
#include <type_traits>

namespace gamekit::inventory {
using E = InventoryError;
using detail::Bag;
using detail::find_item;

// 只为实际写入的容器建立副本。map 保证后续加入其他容器时，已有副本的地址不变。
class InventoryManager::Transaction {
    struct Change {
        Bag* live;
        Bag next;
        explicit Change(Bag& bag) : live(&bag), next(bag) {}
    };
    InventoryManager& owner_;
    std::map<InventoryId, Change> changes_;

public:
    explicit Transaction(InventoryManager& owner) : owner_(owner) {}

    Result<Bag*> edit(InventoryId id, bool reserved = false) {
        if (owner_.is_reserved(id) != reserved) return {E::invalid_argument};
        auto it = owner_.inventories_.find(id);
        if (it == owner_.inventories_.end()) return {E::invalid_inventory};
        auto change = changes_.try_emplace(id, it->second).first;
        return {E::none, &change->second.next};
    }

    InventoryError commit(const Commit& external = [] { return true; }) {
        if (!external) return E::invalid_argument;
        ItemId count = 0;
        for (const auto& [id, change] : changes_)
            for (const auto& item : change.next.items)
                if (!item.id) ++count;

        // 共享序列只做一次原子预留。外部拒绝时允许编号留空，绝不回退其他库存的水位。
        if (count) {
            auto next = owner_.ids_->reserve(count);
            if (!next) return E::id_exhausted;
            for (auto& [id, change] : changes_)
                for (auto& item : change.next.items)
                    if (!item.id) item.id = next++;
        }
        if (!external()) return E::invalid_argument;

        static_assert(std::is_nothrow_move_assignable_v<Bag>);
        for (auto& [id, change] : changes_) *change.live = std::move(change.next);
        return E::none;
    }

    Result<ItemId> finish(Result<ItemInstance*> placed) {
        if (!placed) return {placed.error};
        // 在提交前保留行地址。vector 移动赋值把相同的存储转交给正式容器。
        const auto error = commit();
        if (error != E::none) return {error};
        return {E::none, placed.value->id};
    }

    Result<ItemInstance*> transfer(Bag& source, Bag& target, ItemId id, std::uint32_t quantity, StackPolicy policy) {
        auto from = find_item(source, id);
        if (from == source.items.end()) return {E::invalid_item};
        // 同一容器内的转移仅供拆分使用，源堆必须保留。
        if (&source == &target && quantity >= from->quantity) return {E::insufficient_quantity};
        const auto& definition = owner_.definitions_.at(from->definition_id);
        const auto moved_id = quantity == from->quantity ? id : 0;
        if (const auto error = detail::take(source, from, definition, quantity); error != E::none)
            return {error};
        return detail::place(target, definition, quantity, moved_id, policy);
    }

    // 先同时腾出两侧的格位，再校验替换后的重量。满包也可以等量交换。
    InventoryError exchange(Bag& a, Bag& b, ItemId from_a, ItemId from_b,
                            std::uint32_t slot_a, std::uint32_t slot_b) {
        const auto extract = [&](Bag& bag, ItemId id, ItemInstance& item) {
            if (!id) return E::none;
            auto it = find_item(bag, id);
            if (it == bag.items.end()) return E::invalid_item;
            item = *it;
            return detail::take(bag, it, owner_.definitions_.at(item.definition_id), item.quantity);
        };
        const auto insert = [&](Bag& bag, const ItemInstance& item, std::uint32_t slot) {
            if (!item.id) return E::none;
            const auto& d = owner_.definitions_.at(item.definition_id);
            return detail::place(bag, d, item.quantity, item.id, StackPolicy::separate, slot).error;
        };
        ItemInstance first, second;
        if (auto e = extract(a, from_a, first); e != E::none) return e;
        if (auto e = extract(b, from_b, second); e != E::none) return e;
        if (slot_a == UINT32_MAX && from_a) slot_a = first.slot_index;
        if (slot_b == UINT32_MAX && from_b) slot_b = second.slot_index;
        if (auto e = insert(a, second, slot_a); e != E::none) return e;
        return insert(b, first, slot_b);
    }
};

InventoryError InventoryManager::apply_batch(std::span<const Debit> debits, std::span<const Credit> credits,
                                              const Commit& commit) {
    if ((debits.empty() && credits.empty()) || !commit) return E::invalid_argument;
    Transaction tx(*this);
    for (const auto& debit : debits) {
        auto bag = tx.edit(debit.bag);
        if (!bag) return bag.error;
        auto row = find_item(*bag.value, debit.item);
        if (row == bag.value->items.end()) return E::invalid_item;
        const auto error = detail::take(*bag.value, row, definitions_.at(row->definition_id), debit.quantity);
        if (error != E::none) return error;
    }
    for (const auto& credit : credits) {
        auto bag = tx.edit(credit.bag);
        if (!bag) return bag.error;
        auto d = definitions_.find(std::string(credit.definition));
        if (d == definitions_.end()) return E::unknown_definition;
        const auto placed = detail::place(*bag.value, d->second, credit.quantity, 0, StackPolicy::merge);
        if (!placed) return placed.error;
    }
    return tx.commit(commit);
}

InventoryError InventoryManager::add(InventoryId bag, std::string_view definition, std::uint32_t quantity) {
    const Credit credit{bag, definition, quantity};
    return apply_batch({}, std::span(&credit, 1));
}

InventoryError InventoryManager::remove(InventoryId bag, ItemId item, std::uint32_t quantity) {
    const Debit debit{bag, item, quantity};
    return apply_batch(std::span(&debit, 1), {});
}

InventoryError InventoryManager::add_at(InventoryId bag, std::string_view definition,
                                        std::uint32_t quantity, std::uint32_t slot) {
    return insert_at(bag, 0, definition, quantity, slot);
}

InventoryError InventoryManager::insert_at(InventoryId id, ItemId item, std::string_view definition,
                                           std::uint32_t quantity, std::uint32_t slot) {
    Transaction tx(*this);
    auto bag = tx.edit(id);
    if (!bag) return bag.error;
    if (slot >= bag.value->max_slots) return E::invalid_argument;
    auto d = definitions_.find(std::string(definition));
    if (d == definitions_.end()) return E::unknown_definition;
    const auto placed = detail::place(*bag.value, d->second, quantity, item, StackPolicy::separate, slot);
    return placed ? tx.commit() : placed.error;
}

Result<ItemId> InventoryManager::split(InventoryId id, ItemId item, std::uint32_t quantity) {
    Transaction tx(*this);
    auto bag = tx.edit(id);
    if (!bag) return {bag.error};
    return tx.finish(tx.transfer(*bag.value, *bag.value, item, quantity, StackPolicy::separate));
}

InventoryError InventoryManager::merge(InventoryId id, ItemId source, ItemId target) {
    if (source == target) return E::invalid_argument;
    Transaction tx(*this);
    auto bag = tx.edit(id);
    if (!bag) return bag.error;
    auto from = find_item(*bag.value, source), to = find_item(*bag.value, target);
    if (from == bag.value->items.end() || to == bag.value->items.end()) return E::invalid_item;
    const auto error = detail::combine(*bag.value, from, *bag.value, to, definitions_.at(from->definition_id));
    return error == E::none ? tx.commit() : error;
}

Result<ItemId> InventoryManager::transfer(InventoryId source, InventoryId target, ItemId item,
                                          std::uint32_t quantity, StackPolicy policy) {
    if (source == target || !quantity || (policy != StackPolicy::separate && policy != StackPolicy::merge))
        return {E::invalid_argument};
    Transaction tx(*this);
    auto a = tx.edit(source);
    if (!a) return {a.error};
    auto b = tx.edit(target);
    if (!b) return {b.error};
    return tx.finish(tx.transfer(*a.value, *b.value, item, quantity, policy));
}

InventoryError InventoryManager::transfer(InventoryId source, InventoryId target, std::string_view definition,
                                         std::uint32_t quantity, const Commit& commit) {
    if (source == target || !quantity || !commit) return E::invalid_argument;
    Transaction tx(*this);
    auto a = tx.edit(source);
    if (!a) return a.error;
    auto b = tx.edit(target);
    if (!b) return b.error;
    if (!definitions_.contains(std::string(definition))) return E::unknown_definition;
    // 遍历未修改的源容器，事务副本中删除整堆不会使迭代器失效。
    for (const auto& row : inventories_.at(source).items) {
        if (row.definition_id != definition || !row.available_quantity()) continue;
        const auto moved = std::min(quantity, row.available_quantity());
        auto placed = tx.transfer(*a.value, *b.value, row.id, moved, StackPolicy::merge);
        if (!placed) return placed.error;
        quantity -= moved;
        if (!quantity) return tx.commit(commit);
    }
    return E::insufficient_quantity;
}

Result<Reservation> InventoryManager::reservation(ReservationId id) const {
    const auto it = reservations_.find(id);
    if (it == reservations_.end()) return {E::invalid_argument};
    return {E::none, it->second};
}

InventoryError InventoryManager::reserve(ReservationId id, InventoryId source, std::string_view definition,
                                         std::uint32_t quantity) {
    if (!id || !quantity || reservations_.contains(id)) return E::invalid_argument;
    Transaction tx(*this);
    auto bag = tx.edit(source);
    if (!bag) return bag.error;
    Reservation next{source, std::string(definition), quantity, quantity, {}};
    if (!definitions_.contains(next.definition_id)) return E::unknown_definition;
    for (auto& row : bag.value->items) {
        if (row.definition_id != definition || !row.available_quantity()) continue;
        const auto amount = std::min(quantity, row.available_quantity());
        row.locked_quantity += amount;
        next.allocations.push_back({row.id, amount});
        quantity -= amount;
        if (!quantity) {
            // 插入成功后事务只做无异常移动。插入失败时不发布任何锁。
            return tx.commit([&] { return reservations_.try_emplace(id, std::move(next)).second; });
        }
    }
    return E::insufficient_quantity;
}

InventoryError InventoryManager::deliver(ReservationId id, InventoryId target, std::uint32_t quantity,
                                         std::uint32_t expected_remaining) {
    const auto it = reservations_.find(id);
    if (it == reservations_.end() || !quantity || !expected_remaining ||
        it->second.remaining != expected_remaining || it->second.source == target) return E::invalid_argument;
    if (quantity > expected_remaining) return E::insufficient_quantity;
    Transaction tx(*this);
    auto source = tx.edit(it->second.source);
    if (!source) return source.error;
    auto dest = tx.edit(target);
    if (!dest) return dest.error;
    auto next = it->second;
    next.remaining -= quantity;
    for (auto& part : next.allocations) {
        // 只在候选容器里解除本次交付的份额，其他锁仍受普通扣减规则保护。
        const auto amount = std::min(quantity, part.quantity);
        find_item(*source.value, part.item)->locked_quantity -= amount;
        const auto placed = tx.transfer(*source.value, *dest.value, part.item, amount, StackPolicy::merge);
        if (!placed) return placed.error;
        part.quantity -= amount;
        quantity -= amount;
        if (!quantity) break;
    }
    if (next.remaining)
        std::erase_if(next.allocations, [](const Allocation& part) { return !part.quantity; });
    else
        next.allocations = std::vector<Allocation>{};
    static_assert(std::is_nothrow_move_assignable_v<Reservation>);
    return tx.commit([&] {
        it->second = std::move(next);
        return true;
    });
}

InventoryError InventoryManager::release(ReservationId id) {
    const auto it = reservations_.find(id);
    if (it == reservations_.end() || !it->second.remaining) return E::invalid_argument;
    auto& record = it->second;
    auto& bag = inventories_.at(record.source);
    // 锁定的实例不能移出容器，逐项解锁无需重新放入或分配编号。
    for (const auto& part : record.allocations)
        find_item(bag, part.item)->locked_quantity -= part.quantity;
    record.allocations = std::vector<Allocation>{};
    record.remaining = 0;
    return E::none;
}

InventoryError InventoryManager::move_item(InventoryId source, ItemId item, InventoryId target, std::uint32_t slot) {
    Transaction tx(*this);
    auto a = tx.edit(source);
    if (!a) return a.error;
    auto b = tx.edit(target);
    if (!b) return b.error;
    auto& left = *a.value;
    auto& right = *b.value;
    auto from = find_item(left, item);
    if (from == left.items.end()) return E::invalid_item;
    if (slot == UINT32_MAX) slot = detail::free_slot(right);
    if (slot >= right.max_slots) return E::slots_full;
    auto to = detail::find_slot(right, slot);
    const bool occupied = to != right.items.end();
    if (source == target && from == to) return E::none;
    const auto& d = definitions_.at(from->definition_id);
    if (occupied && to->definition_id == d.id && d.max_stack > 1) {
        const auto error = detail::combine(left, from, right, to, d);
        if (error != E::none) return error;
    } else if (source == target) {
        if (occupied) to->slot_index = from->slot_index;
        from->slot_index = slot;
    } else {
        const auto error = tx.exchange(left, right, item, occupied ? to->id : 0, from->slot_index, slot);
        if (error != E::none) return error;
    }
    return tx.commit();
}

InventoryError InventoryManager::exchange_reserved(InventoryId bag, InventoryId storage, ItemId incoming,
                                                   ItemId outgoing, const Commit& commit, std::uint32_t return_slot) {
    if ((!incoming && !outgoing) || !commit) return E::invalid_argument;
    Transaction tx(*this);
    auto a = tx.edit(bag);
    if (!a) return a.error;
    auto b = tx.edit(storage, true);
    if (!b) return b.error;
    const auto error = tx.exchange(*a.value, *b.value, incoming, outgoing, return_slot, UINT32_MAX);
    return error == E::none ? tx.commit(commit) : error;
}
}
