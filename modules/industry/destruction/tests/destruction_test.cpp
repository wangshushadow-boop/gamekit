#include "gamekit/destruction/destruction.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::destruction;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    DamageTracker wall;
    CHECK(!wall.add(0, 1) && !wall.add(1, 0) && !wall.add(1, -1));
    CHECK(!wall.durability(1));
    CHECK(wall.add(1, 5) && wall.add(2, 7) && wall.add(3, 4) && wall.add(4, 1));
    CHECK(!wall.add(1, 9) && wall.durability(1) == 5);

    const PartId local[]{3, 2, 1, 3};
    const DamageBatch initial[]{{local, 3}};
    const auto first = wall.apply_damage(initial);
    CHECK(first && first->empty());
    CHECK(wall.durability(1) == 2 && wall.durability(2) == 4);
    CHECK(wall.durability(3) == 1 && wall.durability(4) == 1);
    const auto saved = wall.capture();
    const PartId unknown[]{1, 2, 99};
    const DamageBatch invalid[]{{local, 5}, {unknown, 5}};
    const DamageBatch zero[]{{local, 5}, {local, 0}};
    const DamageBatch negative[]{{local, -1}};
    CHECK(!wall.apply_damage(invalid));
    CHECK(!wall.apply_damage(zero) && !wall.apply_damage(negative));
    CHECK(!wall.repair(99, 1) && !wall.repair(1, 0) && !wall.repair(1, -1));
    const auto empty = wall.apply_damage({});
    CHECK(empty && empty->empty() && wall.capture() == saved);

    // 3 先失效。下一批再次命中 3，只有 1 新增失效。
    const DamageBatch batches[]{{local, 1}, {{}, 1}, {local, 1}};
    const std::vector<PartId> failed{3, 1};
    CHECK(wall.apply_damage(batches) == failed);
    CHECK(wall.durability(1) == 0 && wall.durability(3) == 0);
    CHECK(wall.durability(2) == 2 && !wall.add(1, 5));
    DamageTracker restored;
    CHECK(restored.restore(wall.capture()) && restored.capture() == wall.capture());
    const DamageBatch repeated[]{{failed, 1}};
    const auto repeat = restored.apply_damage(repeated);
    CHECK(repeat && repeat->empty());
    constexpr auto limit = std::numeric_limits<std::int64_t>::max();
    CHECK(!restored.repair(1, limit) && !restored.add(1, 5));
    CHECK(restored.repair(2, 2) == 2 && restored.durability(2) == 4);
    CHECK(restored.repair(2, limit) == 3 && restored.durability(2) == 7);
    CHECK(restored.repair(2, 1) == 0 && restored.durability(2) == 7);
    const DamageBatch severe[]{{local, limit}, {local, limit}};
    CHECK(restored.apply_damage(severe) == std::vector<PartId>{2});
    CHECK(restored.durability(2) == 0 && restored.durability(4) == 1);
    CHECK(wall.durability(2) == 2);

    const auto before = wall.capture();
    CHECK(!wall.restore({{0, {1, 1}}}) && wall.capture() == before);
    CHECK(!wall.restore({{1, {0, 0}}}) && wall.capture() == before);
    CHECK(!wall.restore({{1, {limit, limit}}, {2, {1, -1}}}) && wall.capture() == before);
    CHECK(!wall.restore({{1, {5, 6}}}) && wall.capture() == before);
    const std::vector<PartId> sorted{1, 2, 3};
    CHECK(wall.restore(saved) && wall.apply_damage(severe) == sorted);
    CHECK(wall.restore({}) && wall.capture().empty());
}
