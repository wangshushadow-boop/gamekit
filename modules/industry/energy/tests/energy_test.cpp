#include "gamekit/energy/energy.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::energy;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    constexpr Amount loads[] = {4, 0, 5, 2};
    const auto shortage = allocate(5, {2, 6}, loads);
    CHECK(shortage && shortage->supplied == std::vector<Amount>({4, 0, 3, 0}));
    CHECK(shortage->stored == 0 && shortage->curtailed == 0);

    const auto surplus = allocate(18, {2, 6}, loads);
    CHECK(surplus && surplus->supplied == std::vector<Amount>({4, 0, 5, 2}));
    CHECK(surplus->stored == 6 && surplus->curtailed == 3);

    // 缩容不能丢失上一步的储能，扩容后可用同一余额重新结算。
    CHECK(!allocate(14, {surplus->stored, 5}, loads));
    const auto expanded = allocate(14, {surplus->stored, 8}, loads);
    CHECK(expanded && expanded->stored == 8 && expanded->curtailed == 1);

    const auto idle = allocate(3, {1, 6}, {});
    CHECK(idle && idle->supplied.empty() && idle->stored == 4 && idle->curtailed == 0);

    constexpr Amount invalid[] = {4, -1};
    CHECK(!allocate(0, {}, invalid));
    CHECK(!allocate(-1, {}, loads));
    CHECK(!allocate(0, {-1, 2}, {}));
    CHECK(!allocate(0, {0, -1}, {}));
    CHECK(!allocate(0, {3, 2}, {}));

    // 供电和需求总量均可超出单项数值范围。
    constexpr auto limit = std::numeric_limits<Amount>::max();
    constexpr Amount large[] = {1, limit, limit};
    const auto peak = allocate(limit, {limit, limit}, large);
    CHECK(peak && peak->supplied == std::vector<Amount>({1, limit, limit - 1}));
    CHECK(peak->stored == 0 && peak->curtailed == 0);
    const auto full = allocate(limit, {limit - 1, limit}, {});
    CHECK(full && full->stored == limit && full->curtailed == limit - 1);

    for (Amount capacity = 0; capacity <= 6; ++capacity) {
        for (Amount stored = 0; stored <= capacity; ++stored) {
            for (Amount generated = 0; generated <= 18; ++generated) {
                const auto result = allocate(generated, {stored, capacity}, loads);
                CHECK(result && result->supplied.size() == 4);
                Amount available = generated + stored;
                for (std::size_t i = 0; i < result->supplied.size(); ++i) {
                    const auto supplied = result->supplied[i];
                    CHECK(supplied >= 0 && supplied <= loads[i] && supplied <= available);
                    available -= supplied;
                    CHECK(supplied == loads[i] || available == 0);
                }
                CHECK(result->stored >= 0 && result->stored <= capacity);
                CHECK(result->curtailed >= 0 && (result->curtailed == 0 || result->stored == capacity));
                CHECK(available == result->stored + result->curtailed);
            }
        }
    }
}
