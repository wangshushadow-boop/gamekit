#include "gamekit/economy/economy.hpp"
#ifdef GAMEKIT_ECONOMY_YAML
#include "gamekit/economy/template_loader.hpp"
#endif
#include <iostream>
#include <utility>

using namespace gamekit::economy;

int main(int argc, char** argv) {
    MarketDefinition market{1, "market.basic", "gold", {{"iron_sword", 100, 60}}};
#ifdef GAMEKIT_ECONOMY_YAML
    if (argc > 2) return 1;
    if (argc == 2) {
        std::string diagnostic;
        auto result = load_template(argv[1], &diagnostic);
        if (!result) {
            std::cerr << diagnostic << '\n';
            return 1;
        }
        market = std::move(result.value);
    }
#else
    (void)argv;
    if (argc != 1) return 1;
#endif
    EconomyManager manager;
    if (manager.register_currency("gold") || manager.register_market(std::move(market))) return 1;
    const auto player = manager.create_wallet("gold");
    const auto shop = manager.create_wallet("gold");
    if (!player || !shop || manager.deposit(1, player.value, 200) || manager.deposit(2, shop.value, 500)) return 1;
    const TradeRequest purchase{3, "market.basic", "iron_sword", ECONOMY_BUY, 1, {player.value, 1}, {shop.value, 2}};
    if (manager.settle(purchase, [](const Record&) { return true; })) return 1;
    const auto remaining = manager.balance(player.value);
    const auto received = manager.balance(shop.value);
    if (!remaining || !received) return 1;
    std::cout << "player=" << remaining.value << " merchant=" << received.value
              << " ledger=" << manager.ledger().size() << '\n';
    return remaining.value == 100 && received.value == 600 ? 0 : 1;
}
