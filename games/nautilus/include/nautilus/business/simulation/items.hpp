#pragma once

#include "gamekit/equipment/loadout.hpp"
#include "gamekit/inventory/container.hpp"
#include "gamekit/inventory/transaction.hpp"
#include <functional>
#include <optional>
#include <span>

namespace nautilus::business::simulation::items {

// 每堆的 quantity 包含锁定量。穿戴中的实例单列，不计入可扣材料。
struct InventoryView {
    uint64_t owner=0,revision=0;
    std::vector<gamekit::inventory::InventorySnapshot> bags;
    gamekit::equipment::Loadout equipped;
};

struct Material {std::string_view definition;uint32_t quantity;};
struct Changes {
    std::span<const Material> consume;
    std::optional<Material> deliver;
};
struct Delivery {uint64_t bag;std::string definition;uint32_t quantity;};
struct InventoryPlan {
    uint64_t owner=0,revision=0;
    std::vector<gamekit::inventory::Debit> debits;
    std::optional<Delivery> delivery;
    bool current(uint64_t actor,uint64_t version)const noexcept{
        return owner&&owner==actor&&revision==version;
    }
};

using Lookup=std::function<gamekit::inventory::Result<gamekit::inventory::ItemDefinition>(std::string_view)>;
// 一批材料可跨包扣取，一次发放或即时制作的成品必须完整放入一个包。
gamekit::inventory::Result<InventoryPlan> plan_items(const InventoryView&,Changes,uint64_t expected_revision,
    const Lookup& lookup={});
bool can_equip(const gamekit::inventory::ItemInstance&,uint32_t slot,int32_t target_slot)noexcept;
bool bind_quickslot(std::span<uint64_t> slots,uint32_t index,uint64_t item,uint32_t equipment_slot);

} // namespace nautilus::business::simulation::items
