#pragma once

#include "types.hpp"
#include <functional>
#include <string_view>

namespace gamekit::inventory {
enum class StackPolicy { separate, merge };

struct Debit {
    InventoryId bag;
    ItemId item;
    std::uint32_t quantity;
};

struct Credit {
    InventoryId bag;
    std::string_view definition;
    std::uint32_t quantity;
};

// 外部提交须原子且不可重入同一管理器。返回 false 或抛出异常时库存保持原状。
using Commit = std::function<bool()>;
}
