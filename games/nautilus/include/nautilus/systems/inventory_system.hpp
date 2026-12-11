#pragma once
#include "nautilus/nautilus_api.h"
#include "nautilus/universe_types.hpp"
#include "nautilus/systems/gear_catalog.hpp"
#include "nautilus/actor/actor_command.hpp"
#include "gamekit/equipment/equipment_manager.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <array>
#include <optional>
#include <memory>
#include <filesystem>
#include <string_view>
#include <span>
#include <vector>
#include <unordered_map>
#include <functional>

namespace nautilus {
struct Config;
struct WarehouseDefinition;
struct PlayerInventoryView {
    nautilus_player_inventory_state state{};
    std::vector<nautilus_player_item> items;
};

// 玩家容器、物品实例和穿戴映射统一维护；不读取动作时间线或引擎状态。
// 角色属性和物品归属仍以底层 Character / Equipment / Inventory 模块为权威。
class CombatGeometry;
class InventorySystem {
public:
    // 角色与世界容器共享同一实例空间，场景只持有自己的商人/仓库句柄。
    struct ActorLoadout {std::vector<uint64_t> bags;std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn{};std::vector<std::string> names;};
    // 仅在宿主推进权威模拟期间观察已提交的资产变更；不参与预测或候选恢复。
    using MutationSink=std::function<void(ActorId,std::string_view,std::string_view,uint64_t,uint32_t)>;
    class Storage {
        friend class InventorySystem;
    public:
        explicit Storage(gamekit::character::CharacterManager& characters):equipment(characters,inventory){}
    private:
        gamekit::inventory::InventoryManager inventory;
        gamekit::equipment::EquipmentManager equipment;
        std::unordered_map<uint64_t,ActorLoadout> actor_loadouts;
        GearCatalog catalog;
        std::vector<gamekit::equipment::Slot> gear_slots;
        uint64_t revision=1;
        MutationSink mutation_sink;
        bool loaded=false;
    };
    InventorySystem(gamekit::character::CharacterManager& characters,const Config& config,std::shared_ptr<Storage> storage={})
        :config_(config),storage_(storage?std::move(storage):std::make_shared<Storage>(characters)),
         inventory_(storage_->inventory),equipment_(storage_->equipment),actor_loadouts_(storage_->actor_loadouts),
         revision_(storage_->revision),catalog_(storage_->catalog),gear_slots_(storage_->gear_slots){}
    ~InventorySystem();
    std::shared_ptr<Storage> storage()const noexcept{return storage_;}
    void set_mutation_sink(MutationSink sink){storage_->mutation_sink=std::move(sink);}
    uint64_t next_item_id()const noexcept{return inventory_.next_item_id();}
    bool initialize_item_ids(uint64_t next)noexcept{return inventory_.initialize_item_ids(next);}
    bool grant_starter_items(ActorId actor);
    bool equip_starter_main_hand(ActorId actor);
    bool restore_loadout(ActorId actor,const CharacterData& saved,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots);
    bool bind_quickslot(ActorId actor,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots,uint32_t slot,uint64_t item)const;
    InventorySystem(const InventorySystem&)=delete;
    InventorySystem& operator=(const InventorySystem&)=delete;
    void apply_template(const std::filesystem::path& root,const std::filesystem::path& path,const CombatGeometry& geometry,bool validate_only);
    void load_templates(const std::filesystem::path& root);
    void create_merchant();
    bool create_actor_bags(ActorId actor,size_t count,uint32_t slots=0,uint64_t max_weight=0);
    gamekit::inventory::InventoryError give(ActorId actor,std::string_view item,uint32_t quantity=1);
    bool consume_one(ActorId actor,std::string_view item);
    // 重生时使用内部临时容器，保留原始装备实例。
    struct Recovery {uint64_t bag=0;std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn{};std::array<uint64_t,NAUTILUS_SLOT_COUNT> items{};std::vector<uint64_t> actor_bags;std::vector<std::string> bag_names;};
    Recovery release_for_respawn(uint64_t actor);
    void restore_after_respawn(uint64_t actor,const Recovery& recovery);

    const GearCatalog& catalog()const noexcept{return catalog_;}
    size_t gear_count()const noexcept{return catalog_.size();}
    bool valid_item(std::string_view id)const{return bool(inventory_.get_definition(id));}
    std::string item_display_name(std::string_view id)const{return inventory_.get_definition(id).value.name;}
    int gear_index(std::string_view definition)const noexcept{return catalog_.index(definition);}
    std::string_view gear_name(uint32_t index)const{return catalog_.at(index).definition_id;}
    std::string gear_display_name(uint32_t index)const{return inventory_.get_definition(gear_name(index)).value.name;}
    gamekit::equipment::Slot gear_slot(uint32_t gear) const noexcept{return gear_slots_[gear];}
    uint64_t worn_item_for(ActorId actor,uint32_t slot)const noexcept;
    uint32_t item_gear_for(ActorId actor,uint64_t item)const;
    uint64_t grant_npc_item(ActorId actor,uint32_t gear);
    uint64_t first_owned_gear_for(ActorId actor,uint32_t gear)const;
    bool owns_definition(ActorId actor,std::string_view definition)const;
    // 仅成功的物品事务（或恢复候选）使表现缓存失效；不参与存档。
    uint64_t revision() const noexcept{return revision_;}
    // NPC 使用真实 Equipment/Inventory 事务，不借用玩家背包或攻击属性。
    uint32_t worn_for(uint64_t actor,uint32_t slot)const noexcept;
    bool equip_npc(uint64_t actor,uint32_t gear); // 初始发放；运行时换装使用同一 equip_bag_item
    void release_actor(uint64_t actor);
    uint32_t equipment_mask(ActorId actor) const noexcept;
    const std::vector<std::string>& bag_names_for(ActorId actor)const;
    uint32_t owned_count(ActorId actor,std::string_view definition) const;
    uint32_t merchant_item_count(std::string_view definition) const{return item_count(merchant_bag_,definition);}
    struct Material {std::string_view definition;uint32_t quantity;};
    bool take_item(ActorId actor,std::string_view definition,uint32_t quantity=1);
    bool has_materials(ActorId actor,std::span<const Material> materials)const{
        const auto debits=plan_debits(actor,materials);return debits&&!debits->empty();
    }
    bool consume_materials(ActorId actor,std::span<const Material> materials);
    nautilus_error transfer_warehouse(ActorId actor,uint64_t building_id,bool deposit,uint64_t item_id,uint32_t quantity,const WarehouseDefinition&,uint32_t level);
    std::vector<nautilus_player_item> warehouse_items(uint64_t building_id) const;
    std::vector<StoredItem> capture_warehouse(uint64_t building_id) const;
    uint32_t warehouse_used_slots(uint64_t building_id) const;
    bool restore_warehouse(const SavedFacility& facility,const WarehouseDefinition&,uint32_t level);
    void erase_warehouse(uint64_t building_id);
    nautilus_error equip_bag_item(uint64_t actor,uint64_t item_id,int32_t target_slot);
    bool equip_definition(uint64_t actor,uint32_t gear,bool& changed);
    bool valid_unequip_arguments(ActorId actor,uint32_t slot,int32_t bag,uint32_t cell) const noexcept;
    nautilus_error unequip_slot(uint64_t actor,uint32_t slot,int32_t bag,uint32_t cell,bool& swapped);
    nautilus_error move_item(ActorId actor,uint64_t id,uint32_t bag,uint32_t cell);
    nautilus_error rename_bag(ActorId actor,uint32_t bag,std::string_view name);
    uint32_t craft(ActorId actor,uint32_t wood,uint32_t stone,std::string_view product);
    PlayerInventoryView view(uint64_t actor,uint64_t gold) const;
    void capture(ActorId actor,CharacterData& player) const;
    bool restore_merchant_stock(const PlanetProgress& world);
    // 对外只开放原子交易操作，不暴露 InventoryManager 或容器 ID。
    uint32_t trade(gamekit::economy::EconomyManager& economy,uint64_t& request,
        uint64_t player_wallet,uint64_t merchant_wallet,uint32_t action,ActorId actor);
private:
    void changed(ActorId actor,std::string_view operation,std::string_view definition={},uint64_t item=0,uint32_t quantity=0){
        ++revision_;
        if(storage_->mutation_sink)storage_->mutation_sink(actor,operation,definition,item,quantity);
    }
    std::optional<std::vector<gamekit::inventory::InventoryManager::Debit>> plan_debits(ActorId actor,std::span<const Material>)const;
    bool restore_bags(ActorId actor,const CharacterData& saved);
    std::span<const uint64_t> bags_for(ActorId actor) const noexcept;
    gamekit::inventory::InventorySnapshot warehouse_snapshot(uint64_t building_id) const;
    uint64_t ensure_warehouse(uint64_t building_id,const WarehouseDefinition&,uint32_t level);
    nautilus_player_item item_view(uint64_t id,std::string_view definition,uint32_t quantity,
        int32_t slot,int32_t bag_index,uint32_t cell) const;
    std::unordered_map<uint64_t,uint64_t> warehouse_bags_;
    uint32_t item_count(uint64_t bag,std::string_view definition) const;
    std::vector<uint64_t> preferred_bags(ActorId actor,std::string_view item) const;
    const Config& config_;
    std::shared_ptr<Storage> storage_;
    gamekit::inventory::InventoryManager& inventory_;
    gamekit::equipment::EquipmentManager& equipment_;
    std::unordered_map<uint64_t,ActorLoadout>& actor_loadouts_;
    uint64_t merchant_bag_=0;
    uint64_t& revision_;
    GearCatalog& catalog_;
    std::vector<gamekit::equipment::Slot>& gear_slots_;
};
}
