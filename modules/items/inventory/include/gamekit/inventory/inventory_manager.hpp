#pragma once

#include "snapshot.hpp"
#include "transaction.hpp"
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace gamekit::inventory {
// 单一写入方。管理器间只允许共享发号序列，不能复制库存所有权。
class InventoryManager {
public:
    explicit InventoryManager(std::shared_ptr<ItemIdSequence> ids = {})
        : ids_(ids ? std::move(ids) : std::make_shared<ItemIdSequence>()) {}
    InventoryManager(const InventoryManager&) = delete;
    InventoryManager& operator=(const InventoryManager&) = delete;
    InventoryManager(InventoryManager&&) noexcept = default;
    InventoryManager& operator=(InventoryManager&&) noexcept = default;

    InventoryError register_template(ItemDefinition definition);
    [[nodiscard]] Result<ItemDefinition> config(std::string_view id) const;
    [[nodiscard]] InventoryError validate_config(const ItemDefinition& definition) const;
    [[nodiscard]] InventoryError apply_config(ItemDefinition definition);

    Result<InventoryId> create(std::uint32_t max_slots, std::uint64_t max_weight_g);
    [[nodiscard]] Result<InventoryCapacity> config(InventoryId bag) const;
    [[nodiscard]] InventoryError validate_config(const InventoryCapacity& capacity) const;
    [[nodiscard]] InventoryError apply_config(InventoryCapacity capacity);
    InventoryError destroy(InventoryId bag);
    Result<InventorySnapshot> get_snapshot(InventoryId bag) const;
    bool contains_item(ItemId item) const noexcept;

    InventoryError add(InventoryId bag, std::string_view definition, std::uint32_t quantity);
    InventoryError add_at(InventoryId bag, std::string_view definition, std::uint32_t quantity, std::uint32_t slot);
    InventoryError remove(InventoryId bag, ItemId item, std::uint32_t quantity);
    Result<ItemId> split(InventoryId bag, ItemId item, std::uint32_t quantity);
    InventoryError merge(InventoryId bag, ItemId source, ItemId target);
    InventoryError move_item(InventoryId source, ItemId item, InventoryId target, std::uint32_t slot);

    // 指定实例转移，返回最后接收物品的堆编号。按定义转移可跨多个源堆，自动合堆。
    Result<ItemId> transfer(InventoryId source, InventoryId target, ItemId item, std::uint32_t quantity,
                            StackPolicy policy = StackPolicy::separate);
    InventoryError transfer(InventoryId source, InventoryId target, std::string_view definition,
                            std::uint32_t quantity, const Commit& commit = [] { return true; });
    InventoryError apply_batch(std::span<const Debit> debits, std::span<const Credit> credits,
                               const Commit& commit = [] { return true; });

    // 宿主分配非零且不复用的编号。交付按操作前余量校验，重复提交不会再扣货。
    InventoryError reserve(ReservationId id, InventoryId source, std::string_view definition,
                           std::uint32_t quantity);
    InventoryError deliver(ReservationId id, InventoryId target, std::uint32_t quantity,
                           std::uint32_t expected_remaining);
    InventoryError release(ReservationId id);
    [[nodiscard]] Result<Reservation> reservation(ReservationId id) const;

    // 独占绑定只限制重复绑定和销毁。保留容器的物品只能通过完整实例交换写入。
    InventoryError claim(InventoryId bag);
    void release_claim(InventoryId bag) noexcept;
    Result<InventoryId> create_reserved(std::uint32_t max_slots, std::uint64_t max_weight_g);
    InventoryError destroy_reserved(InventoryId bag);
    bool is_reserved(InventoryId bag) const { return reserved_.contains(bag); }
    InventoryError exchange_reserved(InventoryId bag, InventoryId storage, ItemId incoming, ItemId outgoing,
                                     const Commit& commit, std::uint32_t return_slot = UINT32_MAX);

    ItemId next_item_id() const noexcept { return ids_->next(); }
    InventoryState capture() const;
    [[nodiscard]] bool restore(InventoryState state, InventoryError* error = nullptr);
    // 宿主在跨库存恢复时负责全局查重，只接受已发放的编号。
    InventoryError restore_at(InventoryId bag, ItemId item, std::string_view definition,
                              std::uint32_t quantity, std::uint32_t slot);

private:
    class Transaction;
    using WeightChanges = std::vector<std::pair<InventoryId, std::uint64_t>>;
    InventoryError prepare_config(const ItemDefinition& definition, WeightChanges* weights) const;
    InventoryError insert_at(InventoryId bag, ItemId item, std::string_view definition,
                             std::uint32_t quantity, std::uint32_t slot);
    InventoryError destroy_container(InventoryId id, bool reserved);
    std::unordered_set<InventoryId> reserved_, claimed_;
    std::unordered_map<std::string, ItemDefinition> definitions_;
    std::unordered_map<InventoryId, InventorySnapshot> inventories_;
    std::unordered_map<ReservationId, Reservation> reservations_;
    InventoryId next_inventory_id_ = 1;
    std::shared_ptr<ItemIdSequence> ids_;
};
}
