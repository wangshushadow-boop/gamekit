#include "gamekit/composition/trade.hpp"
#include <cstdint>
#include <iostream>

using namespace gamekit;
using namespace gamekit::composition;
using inventory::InventoryError;

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; return 1; } } while (false)

// 所有订单共用一个钱包和同一堆货物。先部分交割，恢复后逆序完成或撤单。
int main() {
    constexpr std::uint32_t count = 10000;
    constexpr std::uint32_t units = 3 * count;
    constexpr economy::Amount budget = 5 * units;
    economy::EconomyManager initial, market;
    inventory::InventoryManager stock, bags;
    for (auto* m : {&initial, &market}) CHECK(m->register_currency("token") == ECONOMY_OK);
    for (auto* b : {&stock, &bags})
        CHECK(b->register_template({1, "ore", "矿石", "material", units, 1}) == InventoryError::none);

    const economy::TradeParty buyer{initial.create_wallet("token").value, stock.create(1, units).value};
    const economy::TradeParty seller{initial.create_wallet("token").value, stock.create(1, units).value};
    CHECK(initial.deposit(1, buyer.wallet, budget) == ECONOMY_OK);
    CHECK(stock.add(seller.delivery_ref, "ore", units) == InventoryError::none);
    const auto order = [&](std::uint32_t i) {
        return EscrowTerms{2 + 3 * i, buyer, seller, "ore", 3, 1 + i % 5};
    };

    economy::Amount paid = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto terms = order(i);
        CHECK(open_escrow(initial, stock, terms) == ECONOMY_OK);
        CHECK(settle_escrow(initial, stock, terms, terms.escrow_id + 1, 1, 3) == ECONOMY_OK);
        paid += terms.unit_price_minor;
    }
    CHECK(market.restore(initial.capture()) && bags.restore(stock.capture()));
    CHECK(market.frozen(buyer.wallet).value == 2 * paid);
    const auto held = bags.get_snapshot(seller.delivery_ref);
    CHECK(held && held.value.items.size() == 1 && held.value.items.front().locked_quantity == 2 * count);
    std::uint32_t delivered = count;
    for (std::uint32_t i = count; i > 0; --i) {
        const auto terms = order(i - 1);
        const auto id = terms.escrow_id;
        CHECK(settle_escrow(market, bags, terms, id + 1, 1, 3) == ECONOMY_OK);
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (i % 2) CHECK(release_escrow(market, bags, terms, id + 2) == ECONOMY_OK);
            else CHECK(settle_escrow(market, bags, terms, id + 2, 2, 2) == ECONOMY_OK);
        }
        if (i % 2 == 0) {
            paid += 2 * terms.unit_price_minor;
            delivered += 2;
        }
        CHECK(market.remaining(id).value == 0 && bags.reservation(id).value.remaining == 0);
    }
    CHECK(market.ledger().size() == 1 + 3 * count);
    CHECK(market.available(buyer.wallet).value == budget - paid && market.frozen(buyer.wallet).value == 0);
    CHECK(market.balance(seller.wallet).value == paid);
    const auto received = bags.get_snapshot(buyer.delivery_ref);
    const auto remaining = bags.get_snapshot(seller.delivery_ref);
    CHECK(received && received.value.items.size() == 1 && received.value.items.front().quantity == delivered);
    CHECK(remaining && remaining.value.items.size() == 1 && remaining.value.items.front().quantity == units - delivered);
    CHECK(!remaining.value.items.front().locked_quantity && !received.value.items.front().locked_quantity);
    std::cout << count << " orders, " << delivered << " units delivered, " << paid << " tokens paid\n";
}
