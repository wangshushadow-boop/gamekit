#include "gamekit/inventory/inventory.hpp"
#include <cstdlib>
#include <iostream>

using namespace gamekit::inventory;
using E = InventoryError;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x << '\n'; std::exit(1); } } while (false)

int main() {
    const ItemDefinition bread{1, "bread", "面包", "food", 10, 200};
    InventoryManager bags;
    CHECK(bags.register_template(bread) == E::none);
    const auto source = bags.create(5, 10000).value;
    const auto target = bags.create(3, 10000).value;
    const auto storage = bags.create_reserved(2, 10000).value;
    CHECK(bags.add(source, "bread", 18) == E::none);
    const auto original = bags.get_snapshot(source).value;
    const auto first = original.items[0].id, second = original.items[1].id;
    CHECK(bags.reserve(0, source, "bread", 1) == E::invalid_argument);
    CHECK(bags.reserve(1, source, "bread", 0) == E::invalid_argument);
    CHECK(bags.reserve(1, source, "unknown", 1) == E::unknown_definition);
    CHECK(bags.reserve(1, storage, "bread", 1) == E::invalid_argument);
    CHECK(bags.reserve(1, source, "bread", 12) == E::none);
    CHECK(bags.reserve(1, source, "bread", 1) == E::invalid_argument);
    CHECK(bags.reserve(2, source, "bread", 7) == E::insufficient_quantity);
    CHECK(!bags.reservation(2));
    CHECK(bags.reserve(2, source, "bread", 2) == E::none);
    const auto locked = bags.get_snapshot(source).value;
    CHECK(locked.weight_g == 3600 && locked.items[0].locked_quantity == 10);
    CHECK(locked.items[1].available_quantity() == 4 && locked.items[1].quantity == 8);

    // 所有扣减入口共享可用量限制。批量扣减后项失败，前项也不生效。
    CHECK(bags.remove(source, first, 1) == E::insufficient_quantity);
    CHECK(bags.split(source, second, 5).error == E::insufficient_quantity);
    CHECK(bags.transfer(source, target, second, 5).error == E::insufficient_quantity);
    CHECK(bags.transfer(source, target, "bread", 5) == E::insufficient_quantity);
    CHECK(bags.exchange_reserved(source, storage, second, 0, [] { return true; }) == E::insufficient_quantity);
    const Debit debits[] = {{source, second, 4}, {source, second, 1}};
    CHECK(bags.apply_batch(debits, {}) == E::insufficient_quantity);
    const auto split = bags.split(source, second, 4);
    CHECK(split && bags.merge(source, second, split.value) == E::insufficient_quantity);
    CHECK(bags.move_item(source, split.value, source, 4) == E::none);
    CHECK(bags.move_item(source, first, source, 2) == E::none);
    CHECK(bags.move_item(source, first, target, 0) == E::insufficient_quantity);
    CHECK(bags.transfer(source, target, "bread", 2) == E::none);
    CHECK(bags.move_item(source, second, target, 0) == E::insufficient_quantity);
    CHECK(bags.merge(source, split.value, second) == E::none);

    // 跨堆交付失败时两侧库存和两份锁都不变。
    const auto tiny = bags.create(1, 10000).value;
    const auto light = bags.create(3, 2000).value;
    CHECK(bags.deliver(1, tiny, 11, 12) == E::slots_full);
    CHECK(bags.deliver(1, light, 11, 12) == E::weight_limit);
    CHECK(bags.deliver(1, storage, 1, 12) == E::invalid_argument);
    CHECK(bags.deliver(1, source, 1, 12) == E::invalid_argument);
    CHECK(bags.deliver(1, target, 0, 12) == E::invalid_argument);
    CHECK(bags.deliver(1, target, 13, 12) == E::insufficient_quantity);
    CHECK(bags.get_snapshot(tiny).value.items.empty() && bags.get_snapshot(light).value.items.empty());
    CHECK(bags.get_snapshot(source).value.weight_g == 3200 && bags.reservation(1).value.remaining == 12);
    CHECK(bags.deliver(1, target, 1, 12) == E::none);
    CHECK(bags.deliver(1, target, 1, 12) == E::invalid_argument);
    CHECK(bags.reservation(1).value.remaining == 11 && bags.reservation(2).value.remaining == 2);

    // 恢复时逐堆核对分配明细和锁定总量，错误快照不能污染空管理器。
    InventoryManager restored;
    CHECK(restored.register_template(bread) == E::none);
    const auto state = bags.capture();
    auto broken = state;
    ++broken.containers.at(source).items[1].locked_quantity;
    CHECK(!restored.restore(broken));
    broken = state;
    broken.reservations.at(1).allocations.front().item = second;
    CHECK(!restored.restore(broken));
    broken = state;
    broken.reservations.at(1).remaining = 0;
    CHECK(!restored.restore(broken));
    broken = state;
    broken.reservations.at(1).source = target;
    CHECK(!restored.restore(broken));
    broken = state;
    broken.reserved.insert(source);
    CHECK(!restored.restore(broken));
    CHECK(restored.restore(state));
    CHECK(restored.deliver(1, target, 1, 12) == E::invalid_argument);
    CHECK(restored.deliver(1, target, 10, 11) == E::none);
    CHECK(restored.release(1) == E::none && restored.release(1) == E::invalid_argument);
    CHECK(restored.deliver(1, target, 1, 1) == E::invalid_argument);
    const auto left = restored.get_snapshot(source).value;
    CHECK(left.items.size() == 1 && left.items[0].id == second && left.items[0].locked_quantity == 2);
    CHECK(left.items[0].available_quantity() == 3 && left.weight_g == 1000);
    CHECK(restored.deliver(2, target, 2, 2) == E::none);
    CHECK(restored.release(2) == E::invalid_argument);
    CHECK(restored.transfer(source, target, "bread", 3) == E::none);
    CHECK(restored.get_snapshot(target).value.weight_g == 3600 && restored.destroy(source) == E::none);

    // 原容器销毁后，已交付和已撤销编号也不能复用。
    InventoryManager final;
    CHECK(final.register_template(bread) == E::none && final.restore(restored.capture()));
    CHECK(final.reserve(1, target, "bread", 1) == E::invalid_argument);
    CHECK(final.reserve(2, target, "bread", 1) == E::invalid_argument);

    // 交付到新堆需要发号，在最后一步失败也不能丢失锁。
    auto ids = std::make_shared<ItemIdSequence>();
    CHECK(ids->initialize(ItemIdSequence::limit));
    InventoryManager exhausted(ids);
    CHECK(exhausted.register_template(bread) == E::none);
    const auto from = exhausted.create(1, 1000).value, to = exhausted.create(1, 1000).value;
    CHECK(exhausted.add(from, "bread", 2) == E::none && exhausted.reserve(1, from, "bread", 2) == E::none);
    CHECK(exhausted.deliver(1, to, 1, 2) == E::id_exhausted);
    CHECK(exhausted.reservation(1).value.remaining == 2 && exhausted.get_snapshot(to).value.items.empty());
    CHECK(exhausted.get_snapshot(from).value.items.front().locked_quantity == 2);
    CHECK(exhausted.deliver(1, to, 2, 2) == E::none);
}
