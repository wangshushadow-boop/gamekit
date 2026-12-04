#pragma once
#include "nautilus/nautilus_api.h"
#include "nautilus/universe_types.hpp"
#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <array>
#include <filesystem>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace nautilus {
struct Config;
struct PlayerInventoryView {
    nautilus_player_inventory_state state{};
    std::vector<nautilus_player_item> items;
};

// 玩家容器、物品实例和穿戴映射统一维护；不读取动作时间线或引擎状态。
// 角色属性和物品归属仍以底层 Character / Equipment / Inventory 模块为权威。
class InventorySystem {
public:
    InventorySystem(gamekit::character::CharacterManager& characters,const Config& config)
        : config_(config),equipment_(characters,inventory_) {}
    InventorySystem(const InventorySystem&)=delete;
    InventorySystem& operator=(const InventorySystem&)=delete;
    void load_templates(const std::filesystem::path& root);
    void create_merchant();
    void create_player_bags();
    void attach(uint64_t actor);
    // 重生时使用内部临时容器，保留原始装备实例。
    struct Recovery {uint64_t bag=0;std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn{};};
    Recovery release_for_respawn(uint64_t actor);
    void restore_after_respawn(uint64_t actor,const Recovery& recovery);

    static constexpr std::array<std::string_view,NAUTILUS_GEAR_COUNT> gear_names={"nautilus_tool","nautilus_steel_tool","nautilus_sword","nautilus_axe","nautilus_bow","nautilus_shield","nautilus_helmet","nautilus_chest","nautilus_leggings","nautilus_boots","nautilus_ring","nautilus_leather_vest"};
    static int gear_index(std::string_view definition);
    gamekit::equipment::Slot gear_slot(uint32_t gear) const noexcept{return gear_slots_[gear];}
    // 仅成功的物品事务（或恢复候选）使表现缓存失效；不参与存档。
    uint64_t revision() const noexcept{return revision_;}
    uint32_t worn(uint32_t slot) const noexcept{return worn_[slot];}
    // NPC 使用真实 Equipment/Inventory 事务，不借用玩家背包或攻击属性。
    uint32_t worn_for(uint64_t actor,uint32_t slot)const noexcept;
    bool equip_npc(uint64_t actor,uint32_t gear); // gear 是现有定义编号 + 1，R3 再替换为通用实例目录
    void release_npc(uint64_t actor);
    uint32_t equipment_mask() const noexcept;
    uint32_t owned_gear_mask() const;
    const std::vector<std::string>& bag_names() const noexcept{return bag_names_;}
    uint32_t player_item_count(std::string_view definition) const;
    uint32_t merchant_item_count(std::string_view definition) const{return item_count(merchant_bag_,definition);}
    gamekit::inventory::InventoryError add_player(std::string_view item,uint32_t quantity);
    bool take_item(std::string_view definition);
    nautilus_error equip_bag_item(uint64_t actor,uint64_t item_id,int32_t target_slot);
    bool equip_definition(uint64_t actor,uint32_t gear,bool& changed);
    bool valid_unequip_arguments(uint32_t slot,int32_t bag,uint32_t cell) const noexcept;
    nautilus_error unequip_slot(uint64_t actor,uint32_t slot,int32_t bag,uint32_t cell,bool& swapped);
    nautilus_error move_item(uint64_t id,uint32_t bag,uint32_t cell);
    nautilus_error rename_bag(uint32_t bag,std::string_view name);
    uint32_t craft(uint32_t wood,uint32_t stone,std::string_view product);
    PlayerInventoryView view(uint64_t actor,uint64_t gold) const;
    void capture(PlayerData& player) const;
    bool restore_bags(uint64_t actor,const PlayerData& player,uint32_t& equipped_count);
    bool restore_merchant_stock(const PlanetProgress& world);
    // 对外只开放原子交易操作，不暴露 InventoryManager 或容器 ID。
    uint32_t trade(gamekit::economy::EconomyManager& economy,uint64_t& request,
        uint64_t player_wallet,uint64_t merchant_wallet,uint32_t action);
private:
    uint32_t item_count(uint64_t bag,std::string_view definition) const;
    std::vector<uint64_t> preferred_bags(std::string_view item) const;
    const Config& config_;
    gamekit::inventory::InventoryManager inventory_;
    gamekit::equipment::EquipmentManager equipment_;
    struct NpcLoadout {uint64_t bag=0;std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn{};};
    std::unordered_map<uint64_t,NpcLoadout> npc_loadouts_;
    uint64_t player_actor_id_=0,merchant_bag_=0;
    uint64_t revision_=1;
    std::vector<uint64_t> bags_;
    std::vector<std::string> bag_names_;
    std::array<gamekit::equipment::Slot,NAUTILUS_GEAR_COUNT> gear_slots_{};
    // 0 为空槽，其他为定义编号 + 1；成功的装备事务才更新映射。
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_{};
};
}
