#pragma once
#include "nautilus/business/simulation/items.hpp"
#include "nautilus/nautilus_api.h"
#include "nautilus/universe_types.hpp"
#include "nautilus/rules/gear_catalog.hpp"
#include "nautilus/ecs/components/actor_command.hpp"
#include "gamekit/composition/loadouts.hpp"
#include "gamekit/production/plan.hpp"
#include "gamekit/inventory/inventory_manager.hpp"
#include "gamekit/economy/transaction.hpp"
#include <array>
#include <memory>
#include <filesystem>
#include <string_view>
#include <span>
#include <vector>
#include <unordered_map>
#include <functional>

namespace gamekit::economy { class EconomyManager; }
namespace nautilus {
struct Config;
struct ItemRoles;
struct WarehouseDefinition;
struct PlayerInventoryView {
    nautilus_player_inventory_state state{};
    std::vector<nautilus_player_item> items;
};

// 游戏层协调容器、装备目录和业务操作。
// 角色属性和物品归属仍以底层 Character / Equipment / Inventory 模块为权威。
class CombatGeometry;
class InventorySystem {
public:
    // 仅在宿主推进权威模拟期间观察已提交的资产变更；不参与预测或候选恢复。
    using MutationSink=std::function<void(ActorId,AssetWriteScope,std::string_view,std::string_view,uint64_t,uint32_t)>;
    InventorySystem(gamekit::character::CharacterManager& characters,const Config& config,
                    std::shared_ptr<gamekit::inventory::ItemIdSequence> ids={})
        :config_(config),ids_(std::move(ids)),inventory_(ids_),equipment_(characters,inventory_){}
    bool contains_item(uint64_t id)const noexcept{return inventory_.contains_item(id);}
    void set_mutation_sink(MutationSink sink){mutation_sink_=std::move(sink);}
    bool grant_starter_items(ActorId actor);
    bool equip_starter_main_hand(ActorId actor);
    bool restore_loadout(ActorId actor,const CharacterData& saved,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots);
    bool bind_quickslot(ActorId actor,std::array<uint64_t,NAUTILUS_QUICKSLOT_COUNT>& slots,uint32_t slot,uint64_t item)const;
    InventorySystem(const InventorySystem&)=delete;
    InventorySystem& operator=(const InventorySystem&)=delete;
    void apply_template(const std::filesystem::path& root,const Config& next,const CombatGeometry& geometry,bool validate_only);
    void load_templates(const std::filesystem::path& root);
    void create_merchant();
    bool create_actor_bags(ActorId actor,size_t count,uint32_t slots=0,uint64_t max_weight=0);
    gamekit::inventory::InventoryError give(ActorId actor,std::string_view item,uint32_t quantity=1,const gamekit::inventory::Commit& commit=[] {return true;});
    bool consume_one(ActorId actor,std::string_view item);
    bool deliver(ActorId seller,ActorId buyer,business::simulation::items::Material material,
                 const gamekit::inventory::Commit& settle);
    // 重生时使用内部临时容器，保留原始装备实例。
    struct Recovery {
        uint64_t bag=0;
        std::vector<uint64_t> actor_bags;
        std::vector<std::string> bag_names;
    };
    Recovery release_for_respawn(uint64_t actor);
    void restore_after_respawn(uint64_t actor,const Recovery& recovery);

    const ItemRoles& roles()const noexcept;
    const GearCatalog& catalog()const noexcept{return catalog_;}
    size_t gear_count()const noexcept{return catalog_.size();}
    bool tradable_stack(std::string_view id)const{
        const auto def=inventory_.config(id);
        return def&&def.value.max_stack>1&&gear_index(id)<0;
    }
    bool valid_item(std::string_view id)const{return bool(inventory_.config(id));}
    std::string item_display_name(std::string_view id)const{return inventory_.config(id).value.name;}
    int gear_index(std::string_view definition)const noexcept{return catalog_.index(definition);}
    std::string_view gear_name(uint32_t index)const{return catalog_.at(index).id;}
    std::string gear_display_name(uint32_t index)const{return inventory_.config(gear_name(index)).value.name;}
    uint32_t gear_slot(uint32_t gear) const noexcept{return gear_slots_[gear];}
    uint64_t worn_item_for(ActorId actor,uint32_t slot)const noexcept;
    uint32_t item_gear_for(ActorId actor,uint64_t item)const;
    uint64_t grant_npc_item(ActorId actor,uint32_t gear);
    uint64_t first_owned_gear_for(ActorId actor,uint32_t gear)const;
    bool owns_definition(ActorId actor,std::string_view definition)const;
    // 仅成功的物品事务（或恢复候选）使表现缓存失效；不参与存档。
    uint64_t revision() const noexcept{return revision_;}
    uint64_t bag_revision(ActorId actor)const{return actor_bags_.at(actor).revision;}
    // NPC 使用真实 Equipment/Inventory 事务，不借用玩家背包或攻击属性。
    uint32_t worn_for(uint64_t actor,uint32_t slot)const noexcept;
    bool equip_npc(uint64_t actor,uint32_t gear); // 初始发放；运行时换装使用同一 equip_bag_item
    void release_actor(uint64_t actor);
    uint32_t equipment_mask(ActorId actor) const noexcept;
    const std::vector<std::string>& bag_names_for(ActorId actor)const;
    uint32_t owned_count(ActorId actor,std::string_view definition) const;
    uint32_t merchant_item_count(std::string_view definition) const{return item_count(merchant_bag_,definition);}
    business::simulation::items::InventoryView inventory_view(ActorId actor)const;
    bool take_item(ActorId actor,std::string_view definition,uint32_t quantity=1,const gamekit::inventory::Commit& commit=[] {return true;});
    bool has_materials(ActorId actor,std::span<const business::simulation::items::Material> materials)const;
    bool consume_materials(ActorId actor,std::span<const business::simulation::items::Material> materials,const gamekit::inventory::Commit& commit=[] {return true;});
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
    uint32_t craft(ActorId actor,const gamekit::production::ProductionPlan& plan);
    PlayerInventoryView view(uint64_t actor,uint64_t gold) const;
    void capture(ActorId actor,CharacterData& player) const;
    bool restore_merchant_stock(const PlanetProgress& world);
    // 对外只开放原子交易操作，不暴露 InventoryManager 或容器 ID。
    bool trade(ActorId actor,gamekit::economy::EconomyManager& economy,gamekit::economy::TradeRequest request);
private:
    void changed(ActorId actor,AssetWriteScope scope,std::string_view operation,std::string_view definition={},uint64_t item=0,uint32_t quantity=0){
        actor_bags_.at(actor).revision=++revision_;
        if(mutation_sink_)mutation_sink_(actor,scope,operation,definition,item,quantity);
    }
    gamekit::inventory::InventoryError apply_items(ActorId actor,business::simulation::items::Changes changes,
        const gamekit::inventory::Commit& commit=[] {return true;});
    nautilus_error equip_from_bag(ActorId actor,uint64_t bag,const gamekit::inventory::ItemInstance& item,int32_t target_slot);
    std::span<const uint64_t> bags_for(ActorId actor) const noexcept;
    gamekit::inventory::InventorySnapshot warehouse_snapshot(uint64_t building_id) const;
    uint64_t ensure_warehouse(uint64_t building_id,const WarehouseDefinition&,uint32_t level);
    nautilus_player_item item_view(uint64_t id,std::string_view definition,uint32_t quantity,
        int32_t slot,int32_t bag_index,uint32_t cell) const;
    std::unordered_map<uint64_t,uint64_t> warehouse_bags_;
    uint32_t item_count(uint64_t bag,std::string_view definition) const;
    std::vector<uint64_t> preferred_bags(ActorId actor,std::string_view item) const;
    const Config& config_;
    std::shared_ptr<gamekit::inventory::ItemIdSequence> ids_;
    gamekit::inventory::InventoryManager inventory_;
    size_t item_count_=0;
    gamekit::composition::Loadouts equipment_;
    struct ActorBags {std::vector<uint64_t> bags;std::vector<std::string> names;bool npc=false;uint64_t revision=0;};
    std::unordered_map<uint64_t,ActorBags> actor_bags_;
    uint64_t merchant_bag_=0;
    uint64_t revision_=1;
    GearCatalog catalog_;
    std::vector<uint32_t> gear_slots_;
    MutationSink mutation_sink_;
};
}
