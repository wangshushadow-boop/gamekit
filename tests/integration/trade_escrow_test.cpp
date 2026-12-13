#include "gamekit/composition/trade.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace gamekit::composition;
using namespace gamekit::economy;
using namespace gamekit::inventory;

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " #x "\n"; std::exit(1); } } while (false)

void configure(EconomyManager& market, InventoryManager& bags) {
    CHECK(market.register_currency("gold") == ECONOMY_OK);
    CHECK(bags.register_template({1, "bread", "Bread", "food", 10, 10}) == InventoryError::none);
}

struct Shop {
    EconomyManager market;
    InventoryManager bags;
    EscrowTerms terms{};

    Shop() {
        configure(market, bags);
        const TradeParty buyer{market.create_wallet("gold").value, bags.create(1, 100).value};
        const TradeParty seller{market.create_wallet("gold").value, bags.create(3, 300).value};
        terms = {10, buyer, seller, "bread", 12, 5};
        CHECK(market.deposit(1, buyer.wallet, 100) == ECONOMY_OK);
        CHECK(bags.add(seller.delivery_ref, "bread", 15) == InventoryError::none);
    }
};

void check_state(const EconomyManager& market, const InventoryManager& bags, const EscrowTerms& terms,
                 std::uint32_t delivered, std::uint32_t locked, std::uint64_t records) {
    const auto& [id, buyer, seller, item, quantity, price] = terms;
    CHECK(market.ledger().size() == records);
    CHECK(market.balance(buyer.wallet).value == 100 - delivered * price);
    CHECK(market.balance(seller.wallet).value == delivered * price);
    CHECK(market.available(buyer.wallet).value == 100 - (delivered + locked) * price);
    CHECK(market.frozen(buyer.wallet).value == locked * price);
    CHECK(market.remaining(id) && market.remaining(id).value == locked * price);
    const auto reservation = bags.reservation(id);
    CHECK(reservation && reservation.value.remaining == locked && reservation.value.quantity == quantity);
    const auto stock = bags.get_snapshot(seller.delivery_ref).value;
    std::uint32_t total = 0, held = 0;
    for (const auto& row : stock.items) {
        CHECK(row.definition_id == item);
        total += row.quantity;
        held += row.locked_quantity;
    }
    CHECK(total == 15 - delivered && held == locked);
    const auto bag = bags.get_snapshot(buyer.delivery_ref).value;
    CHECK(delivered ? bag.items.size() == 1 && bag.items.front().quantity == delivered : bag.items.empty());
}

void partial_delivery_and_recovery() {
    Shop shop;
    auto& [market, bags, terms] = shop;
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    CHECK(settle_escrow(market, bags, terms, 11, 13, 12) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(settle_escrow(market, bags, terms, 11, 11, 12) == ECONOMY_DELIVERY_REJECTED);
    check_state(market, bags, terms, 0, 12, 2);
    CHECK(settle_escrow(market, bags, terms, 11, 4, 12) == ECONOMY_OK);
    CHECK(settle_escrow(market, bags, terms, 11, 4, 8) == ECONOMY_REQUEST_CONFLICT);
    CHECK(settle_escrow(market, bags, terms, 11, 3, 12) == ECONOMY_REQUEST_CONFLICT);
    CHECK(settle_escrow(market, bags, terms, 12, 4, 12) == ECONOMY_DELIVERY_REJECTED);
    CHECK(release_escrow(market, bags, terms, 11) == ECONOMY_REQUEST_CONFLICT);
    check_state(market, bags, terms, 4, 8, 3);

    EconomyManager restored;
    InventoryManager inventory;
    configure(restored, inventory);
    CHECK(restored.restore(market.capture()));
    CHECK(inventory.restore(bags.capture()));
    CHECK(settle_escrow(restored, inventory, terms, 11, 4, 12) == ECONOMY_OK);
    CHECK(settle_escrow(restored, inventory, terms, 12, 6, 8) == ECONOMY_OK);
    check_state(restored, inventory, terms, 10, 2, 4);
    CHECK(release_escrow(restored, inventory, terms, 13) == ECONOMY_OK);
    CHECK(release_escrow(restored, inventory, terms, 13) == ECONOMY_OK);
    CHECK(open_escrow(restored, inventory, terms) == ECONOMY_OK);
    CHECK(settle_escrow(restored, inventory, terms, 11, 4, 12) == ECONOMY_OK);
    CHECK(settle_escrow(restored, inventory, terms, 14, 1, 2) == ECONOMY_INSUFFICIENT_FUNDS);
    CHECK(release_escrow(restored, inventory, terms, 14) == ECONOMY_INSUFFICIENT_FUNDS);
    check_state(restored, inventory, terms, 10, 0, 5);
}

void rejected_orders() {
    Shop shop;
    auto& [market, bags, terms] = shop;
    auto invalid = terms;
    invalid.unit_price_minor = 0;
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_INVALID_ARGUMENT);
    invalid.unit_price_minor = std::numeric_limits<Amount>::max();
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_OVERFLOW);
    invalid.unit_price_minor = 10;
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_INSUFFICIENT_FUNDS);
    invalid = terms;
    invalid.quantity = 16;
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_DELIVERY_REJECTED);
    invalid = terms;
    invalid.buyer.delivery_ref = bags.create_reserved(1, 100).value;
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_DELIVERY_REJECTED);
    CHECK(market.register_currency("silver") == ECONOMY_OK);
    invalid = terms;
    invalid.seller.wallet = market.create_wallet("silver").value;
    CHECK(open_escrow(market, bags, invalid) == ECONOMY_DELIVERY_REJECTED);
    CHECK(!bags.reservation(10) && !market.remaining(10) && market.ledger().size() == 1);
    CHECK(market.available(terms.buyer.wallet).value == 100);
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    check_state(market, bags, terms, 0, 12, 2);
}

void changed_terms_and_mismatched_inventory() {
    Shop shop;
    auto& [market, bags, terms] = shop;
    CHECK(settle_escrow(market, bags, terms, 11, 1, 12) == ECONOMY_INVALID_FREEZE);
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    auto changed = terms;
    changed.quantity = 6;
    changed.unit_price_minor = 10;
    CHECK(open_escrow(market, bags, changed) == ECONOMY_REQUEST_CONFLICT);
    CHECK(settle_escrow(market, bags, changed, 11, 2, 6) == ECONOMY_REQUEST_CONFLICT);
    changed = terms;
    changed.buyer.delivery_ref = bags.create(2, 200).value;
    CHECK(settle_escrow(market, bags, changed, 11, 2, 12) == ECONOMY_REQUEST_CONFLICT);
    changed = terms;
    changed.seller.wallet = market.create_wallet("gold").value;
    CHECK(settle_escrow(market, bags, changed, 11, 2, 12) == ECONOMY_REQUEST_CONFLICT);
    changed = terms;
    changed.item_definition_id = "rice";
    CHECK(release_escrow(market, bags, changed, 11) == ECONOMY_REQUEST_CONFLICT);
    check_state(market, bags, terms, 0, 12, 2);

    // 模拟宿主误用了不同批次的库存快照。不能只释放一边或继续交付。
    CHECK(bags.deliver(10, terms.buyer.delivery_ref, 1, 12) == InventoryError::none);
    CHECK(settle_escrow(market, bags, terms, 11, 2, 11) == ECONOMY_DELIVERY_REJECTED);
    CHECK(release_escrow(market, bags, terms, 11) == ECONOMY_DELIVERY_REJECTED);
    CHECK(bags.reservation(10).value.remaining == 11 && market.remaining(10).value == 60);
    CHECK(market.ledger().size() == 2);
}

void full_delivery() {
    Shop shop;
    auto& [market, bags, terms] = shop;
    terms.quantity = 10;
    const auto limit = std::numeric_limits<Amount>::max();
    CHECK(market.deposit(2, terms.seller.wallet, limit) == ECONOMY_OK);
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    CHECK(settle_escrow(market, bags, terms, 11, 10, 10) == ECONOMY_OVERFLOW);
    CHECK(market.remaining(10).value == 50 && bags.reservation(10).value.remaining == 10);
    CHECK(market.withdraw(3, terms.seller.wallet, limit) == ECONOMY_OK);
    CHECK(settle_escrow(market, bags, terms, 11, 10, 10) == ECONOMY_OK);
    CHECK(release_escrow(market, bags, terms, 12) == ECONOMY_INSUFFICIENT_FUNDS);
    check_state(market, bags, terms, 10, 0, 5);
}

void closed_wallet() {
    Shop shop;
    auto& [market, bags, terms] = shop;
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    CHECK(market.destroy_wallet(terms.seller.wallet) == ECONOMY_OK);
    CHECK(open_escrow(market, bags, terms) == ECONOMY_OK);
    CHECK(settle_escrow(market, bags, terms, 11, 1, 12) == ECONOMY_INVALID_WALLET);
    CHECK(bags.reservation(10).value.remaining == 12 && market.remaining(10).value == 60);
    CHECK(release_escrow(market, bags, terms, 12) == ECONOMY_OK);
    CHECK(market.available(terms.buyer.wallet).value == 100 && bags.reservation(10).value.remaining == 0);
    CHECK(market.ledger().size() == 3);
}
}

int main() {
    rejected_orders();
    partial_delivery_and_recovery();
    changed_terms_and_mismatched_inventory();
    full_delivery();
    closed_wallet();
    std::cout << "Escrow transaction invariants passed\n";
}
