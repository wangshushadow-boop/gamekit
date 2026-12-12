#include "gamekit/inventory/item.hpp"
#include <algorithm>
#include <string_view>

namespace gamekit::inventory {
bool ItemIdSequence::initialize(ItemId first) noexcept {
    ItemId initial = 1;
    return first && first <= limit + 1 &&
           next_.compare_exchange_strong(initial, first, std::memory_order_relaxed);
}

ItemId ItemIdSequence::reserve(ItemId count) noexcept {
    auto first = next();
    do {
        if (count > limit + 1 - first) return 0;
    } while (!next_.compare_exchange_weak(first, first + count, std::memory_order_relaxed));
    return first;
}

namespace {
bool identifier(std::string_view id) {
    return !id.empty() && id.size() <= 63 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
    });
}
}

bool valid_definition(const ItemDefinition& d) {
    return d.schema_version == 1 && identifier(d.id) && !d.name.empty() &&
        identifier(d.category) && d.max_stack > 0;
}
}
