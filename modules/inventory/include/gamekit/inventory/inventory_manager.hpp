#pragma once
#include "inventory_types.hpp"
#include <string_view>
#include <atomic>
#include <utility>
#include <memory>
#include <span>
#include <functional>
#include <unordered_set>
#include <unordered_map>

namespace gamekit::inventory {
// 独立库存可共用同一编号序列。仅发号是并发操作，不共享容器或物品记录。
class ItemIdSequence {
public:
    static constexpr ItemId limit=9007199254740991ULL;
    ItemId next()const noexcept{return next_.load(std::memory_order_relaxed);}
    // 仅用于尚未发号的恢复候选，不允许回退。
    bool initialize(ItemId first)noexcept;
private:
    friend class InventoryManager;
    ItemId reserve(ItemId count)noexcept;
    std::atomic<ItemId> next_{1};
};

// 拥有物品实例与唯一归属；不依赖角色或装备。调用者串行调用。
class InventoryManager {
public:
    InventoryManager():ids_(std::make_shared<ItemIdSequence>()){}
    explicit InventoryManager(std::shared_ptr<ItemIdSequence> ids)
        :ids_(ids?std::move(ids):std::make_shared<ItemIdSequence>()){}
    struct Snapshot {
        std::unordered_map<InventoryId,InventorySnapshot> containers;
        std::unordered_set<InventoryId> reserved,claimed;
        InventoryId next_container;
        ItemId next_item;
    };
    Snapshot capture()const;
    // 在已注册模板的空管理器恢复。跨域共享序列由宿主预先初始化。
    [[nodiscard]] bool restore(Snapshot snapshot,InventoryError* error=nullptr);
    InventoryError replace_template(ItemDefinition definition,bool validate_only);
    InventoryError register_template(ItemDefinition definition);
    Result<ItemDefinition> get_definition(std::string_view definition_id) const;
    Result<InventoryId> create(std::uint32_t max_slots, std::uint64_t max_weight_g);
    InventoryError destroy(InventoryId inventory_id); // 仅允许空背包
    Result<InventorySnapshot> get_snapshot(InventoryId inventory_id) const;
    InventoryError add(InventoryId inventory_id, std::string_view definition_id, std::uint32_t quantity);
    // 指定空格创建新实例，不自动合并。
    InventoryError add_at(InventoryId id,std::string_view definition_id,std::uint32_t quantity,std::uint32_t slot);
    // 全局单调分配；实例编号必须可被网络 JSON 精确表示。
    static constexpr ItemId max_item_id=ItemIdSequence::limit;
    ItemId next_item_id() const noexcept{return ids_->next();}
    bool contains_item(ItemId item)const noexcept;
    // 候选恢复原始实例，不分配新 ID。
    InventoryError restore_at(InventoryId id,ItemId item,std::string_view definition_id,std::uint32_t quantity,std::uint32_t slot);
    // 移动完整堆；空格移动、异种交换、同种尽量合并。失败无副作用。
    InventoryError move_item(InventoryId source,ItemId item,InventoryId target,std::uint32_t slot);
    // 准备精确扣减与新增的完整候选容器，成功后一次提交；外部回调必须是原子且不可重入。
    struct Debit {InventoryId bag;ItemId item;std::uint32_t quantity;};
    struct Credit {InventoryId bag;std::string_view definition;std::uint32_t quantity;};
    InventoryError apply_batch(std::span<const Debit>,std::span<const Credit>,
                               const std::function<bool()>& commit_other=[] {return true;});
    InventoryError remove(InventoryId inventory_id, ItemId item_id, std::uint32_t quantity);
    Result<ItemId> split(InventoryId inventory_id, ItemId item_id, std::uint32_t quantity);
    InventoryError merge(InventoryId inventory_id, ItemId source_id, ItemId target_id);
    Result<ItemId> transfer(InventoryId source_id, InventoryId target_id, ItemId item_id, std::uint32_t quantity);
    // 精确源实例的物资转移，目标可合并堆叠；失败不改变两端。
    InventoryError transfer_stack(InventoryId source,InventoryId target,ItemId item,std::uint32_t quantity);
    // 可堆叠商品交易：按定义转移数量，合并目标堆；先准备副本，回调成功才提交。
    // 回调不得重入 InventoryManager，失败或异常不得改变外部状态。
    InventoryError transfer_quantity(InventoryId source,InventoryId target,std::string_view definition_id,
                                     std::uint32_t quantity,const std::function<bool()>& commit_other);
    // 保留容器仅供组合模块使用，普通增删/转移接口拒绝写入。
    Result<InventoryId> create_reserved(std::uint32_t max_slots, std::uint64_t max_weight_g);
    InventoryError destroy_reserved(InventoryId id);
    InventoryError claim(InventoryId id);
    void release_claim(InventoryId id) noexcept;
    bool is_reserved(InventoryId id) const { return reserved_.contains(id); }
    // 双向交换完整实例，0 表示该方向不移动。先准备两份容器数据，
    // commit_other 成功后仅执行不抛异常的提交；回调不得重入 InventoryManager。
    InventoryError exchange_items(InventoryId a, InventoryId b, ItemId from_a, ItemId from_b,
                                  const std::function<bool()>& commit_other,
                                  std::uint32_t target_a=UINT32_MAX,std::uint32_t target_b=UINT32_MAX);
private:
    InventoryError insert_at(InventoryId,ItemId,std::string_view,std::uint32_t,std::uint32_t);
    std::unordered_set<InventoryId> reserved_, claimed_;
    std::unordered_map<std::string, ItemDefinition> definitions_;
    std::unordered_map<InventoryId, InventorySnapshot> inventories_;
    InventoryId next_inventory_id_ = 1;
    std::shared_ptr<ItemIdSequence> ids_;
};
}
