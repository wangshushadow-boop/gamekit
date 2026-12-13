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
    const auto first = wall.apply_damage(local, 3);
    CHECK(first && first->empty());
    CHECK(wall.durability(1) == 2 && wall.durability(2) == 4);
    CHECK(wall.durability(3) == 1 && wall.durability(4) == 1);
    const auto saved = wall.capture();
    const PartId unknown[]{1, 2, 99};
    CHECK(!wall.apply_damage(unknown, 5));
    CHECK(!wall.apply_damage(local, 0) && !wall.apply_damage(local, -1));
    const auto empty = wall.apply_damage({}, 1);
    CHECK(empty && empty->empty() && wall.capture() == saved);

    const std::vector<PartId> failed{1, 3};
    CHECK(wall.apply_damage(local, 2) == failed);
    CHECK(wall.durability(1) == 0 && wall.durability(3) == 0);
    CHECK(wall.durability(2) == 2 && !wall.add(1, 5));
    DamageTracker restored;
    CHECK(restored.restore(wall.capture()) && restored.capture() == wall.capture());
    const auto repeat = restored.apply_damage(failed, 1);
    CHECK(repeat && repeat->empty());
    constexpr auto limit = std::numeric_limits<std::int64_t>::max();
    CHECK(restored.apply_damage(local, limit) == std::vector<PartId>{2});
    CHECK(restored.durability(2) == 0 && restored.durability(4) == 1);
    CHECK(wall.durability(2) == 2);

    const auto before = wall.capture();
    CHECK(!wall.restore({{0, 1}}) && wall.capture() == before);
    CHECK(!wall.restore({{1, limit}, {2, -1}}) && wall.capture() == before);
    CHECK(wall.restore(saved) && wall.apply_damage(local, 2) == failed);
    CHECK(wall.restore({}) && wall.capture().empty());
}
