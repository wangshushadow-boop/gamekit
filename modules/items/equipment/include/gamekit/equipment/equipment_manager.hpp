#pragma once

#include "definition.hpp"
#include "slot.hpp"
#include "snapshot.hpp"
#include <cstddef>
#include <functional>
#include <span>
#include <unordered_set>

namespace gamekit::equipment {
// 每个管理器由宿主串行写入。回调只提交外部状态，不可重入。
class EquipmentManager {
public:
    using Commit = std::function<bool(ItemId outgoing, const EquipmentDefinition* incoming)>;
    using Update = std::function<bool(const EquipmentDefinition& next)>;

    EquipmentManager() = default;
    EquipmentManager(const EquipmentManager&) = delete;
    EquipmentManager& operator=(const EquipmentManager&) = delete;

    [[nodiscard]] Layout config() const { return layout_; }
    [[nodiscard]] EquipmentError validate_config(const Layout& layout) const;
    [[nodiscard]] EquipmentError apply_config(Layout layout);
    std::size_t slot_count() const noexcept { return layout_.size(); }

    EquipmentError register_template(EquipmentDefinition definition, std::string category);
    [[nodiscard]] Result<EquipmentDefinition> config(const std::string& item_definition_id) const;
    // 校验回调仅检查外部修正，提交回调须原子更新外部状态。
    [[nodiscard]] EquipmentError validate_config(const EquipmentDefinition& definition, const Update& check = {}) const;
    [[nodiscard]] EquipmentError apply_config(EquipmentDefinition definition, const Update& update = {});

    EquipmentError attach(OwnerId owner);
    EquipmentError detach(OwnerId owner);
    // 空视图表示未绑定。只读借用截至下一次写入，跨帧持有请复制。
    std::span<const Equipped> get_loadout(OwnerId owner) const noexcept;
    EquipmentError change(OwnerId owner, std::size_t slot, Operation operation,
                          Equipped incoming = {}, const Commit& commit = {});

    EquipmentState capture() const;
    [[nodiscard]] bool restore(EquipmentState state, EquipmentError* error = nullptr);

private:
    struct Registered {
        EquipmentDefinition definition;
        std::string category;
    };
    EquipmentError resolve(std::size_t slot, const Equipped& item, const EquipmentDefinition*& definition) const;

    Layout layout_;
    std::unordered_map<std::string, Registered> definitions_;
    std::unordered_map<OwnerId, Loadout> owners_;
    std::unordered_set<ItemId> used_;
};
}
