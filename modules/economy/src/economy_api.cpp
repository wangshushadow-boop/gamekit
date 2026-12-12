#include "gamekit/economy/economy_api.h"
#include "gamekit/economy/economy_manager.hpp"
#ifdef GAMEKIT_ECONOMY_YAML
#include "gamekit/economy/economy_yaml_api.h"
#include "gamekit/economy/template_loader.hpp"
#endif
#include <cstddef>
#include <utility>

using namespace gamekit::economy;
struct economy_context { EconomyManager manager; };

static_assert(sizeof(economy_record) == 248 && sizeof(economy_price) == 16);
static_assert(offsetof(economy_record, operation) == 48 && offsetof(economy_record, item_definition_id) == 56);

namespace {
template<class F>
economy_error guard(F fn) noexcept {
    try { return fn(); }
    catch (...) { return ECONOMY_INTERNAL_ERROR; }
}

template<class T>
economy_error write_result(Result<T> result, T* out) noexcept {
    if (result) *out = result.value;
    return result.error;
}
}

extern "C" {
economy_context* economy_create_context(void) {
    try { return new economy_context; }
    catch (...) { return nullptr; }
}

void economy_destroy_context(economy_context* c) { delete c; }

economy_error economy_register_currency(economy_context* c, const char* id) {
    if (!c || !id) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return c->manager.register_currency(id); });
}

economy_error economy_register_market(economy_context* c, const char* market, const char* currency,
                                      const economy_quote_entry* quotes, uint32_t count) {
    if (!c || !market || !currency || !quotes || !count) return ECONOMY_INVALID_ARGUMENT;
    return guard([&]() -> Error {
        MarketDefinition definition{1, market, currency, {}};
        definition.quotes.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            const auto& q = quotes[i];
            if (!q.item_definition_id) return ECONOMY_INVALID_ARGUMENT;
            definition.quotes.push_back({q.item_definition_id, q.buy_price_minor, q.sell_price_minor});
        }
        return c->manager.register_market(std::move(definition));
    });
}

#ifdef GAMEKIT_ECONOMY_YAML
economy_error economy_load_template(economy_context* c, const char* path) {
    if (!c || !path || !*path) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] {
        auto result = load_template(std::filesystem::u8path(path));
        return result ? c->manager.register_market(std::move(result.value)) : result.error;
    });
}
#endif

economy_error economy_create_wallet(economy_context* c, const char* currency, uint64_t* out) {
    if (!c || !currency || !out) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return write_result(c->manager.create_wallet(currency), out); });
}

economy_error economy_destroy_wallet(economy_context* c, uint64_t wallet) {
    if (!c) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return c->manager.destroy_wallet(wallet); });
}

economy_error economy_get_balance(const economy_context* c, uint64_t wallet, uint64_t* out) {
    if (!c || !out) return ECONOMY_INVALID_ARGUMENT;
    return write_result(c->manager.balance(wallet), out);
}

economy_error economy_deposit(economy_context* c, uint64_t id, uint64_t wallet, uint64_t amount) {
    if (!c) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return c->manager.deposit(id, wallet, amount); });
}

economy_error economy_withdraw(economy_context* c, uint64_t id, uint64_t wallet, uint64_t amount) {
    if (!c) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return c->manager.withdraw(id, wallet, amount); });
}

economy_error economy_transfer(economy_context* c, uint64_t id, uint64_t from, uint64_t to, uint64_t amount) {
    if (!c) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return c->manager.transfer(id, from, to, amount); });
}

economy_error economy_calculate_price(uint64_t base, uint32_t bps, uint32_t quantity, economy_price* out) {
    if (!out) return ECONOMY_INVALID_ARGUMENT;
    return write_result(calculate_price(base, bps, quantity), out);
}

economy_error economy_quote(const economy_context* c, const char* market, const char* item,
                            uint32_t op, uint32_t quantity, economy_price* out) {
    if (!c || !market || !item || !out) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] { return write_result(c->manager.quote(market, item, op, quantity), out); });
}

economy_error economy_settle(economy_context* c, uint64_t id, const char* market, const char* item,
                             uint32_t op, uint32_t quantity, uint64_t player, uint64_t merchant,
                             uint64_t player_ref, uint64_t merchant_ref, economy_delivery deliver, void* user) {
    if (!c || !market || !item || !deliver) return ECONOMY_INVALID_ARGUMENT;
    return guard([&] {
        return c->manager.settle({id, market, item, op, quantity, {player, player_ref}, {merchant, merchant_ref}},
            [&](const Record& record) { return deliver(user, &record) != 0; });
    });
}

uint64_t economy_get_ledger_count(const economy_context* c) { return c ? c->manager.ledger().size() : 0; }
uint32_t economy_get_record_stride(void) { return sizeof(economy_record); }

economy_error economy_get_ledger(const economy_context* c, uint64_t offset, economy_record* out,
                                 uint32_t capacity, uint32_t* written) {
    if (!c || !written || (capacity && !out)) return ECONOMY_INVALID_ARGUMENT;
    const auto rows = capacity ? std::span<Record>(out, capacity) : std::span<Record>{};
    return c->manager.ledger().read(offset, rows, *written);
}
}
