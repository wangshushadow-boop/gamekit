#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
namespace nautilus {
namespace {
namespace eq=gamekit::equipment;
template<class T> auto checked(T result){
    if(!result)throw std::runtime_error("玩家快照读取失败");
    return std::move(result.value);
}
template<size_t N> void copy_text(char (&out)[N],std::string_view text){
    if(text.size()>=N)throw std::runtime_error("玩家物品定义字段超长");
    std::copy(text.begin(),text.end(),out);
    out[text.size()]='\0';
}
static_assert(static_cast<int>(eq::Slot::main_hand)==NAUTILUS_SLOT_MAIN_HAND);
static_assert(static_cast<int>(eq::Slot::off_hand)==NAUTILUS_SLOT_OFF_HAND);
static_assert(static_cast<int>(eq::Slot::head)==NAUTILUS_SLOT_HEAD);
static_assert(static_cast<int>(eq::Slot::chest)==NAUTILUS_SLOT_CHEST);
static_assert(static_cast<int>(eq::Slot::legs)==NAUTILUS_SLOT_LEGS);
static_assert(static_cast<int>(eq::Slot::feet)==NAUTILUS_SLOT_FEET);
static_assert(static_cast<int>(eq::Slot::ring)==NAUTILUS_SLOT_RING);
static_assert(eq::slot_count==NAUTILUS_SLOT_COUNT);
}
nautilus_player_attributes Game::player_attributes() const{
    const auto s=checked(characters_.get_snapshot(actors_[0].id));
    const auto& a=s.effective_attributes;
    return {s.health,a.max_health,s.stamina,a.max_stamina,a.attack,a.defense,a.movement_speed_mps,0};
}
PlayerInventoryView Game::player_inventory() const{
    const auto equipment=checked(equipment_.get_loadout(actors_[0].id));
    PlayerInventoryView view;
    auto& s=view.state;
    s.gold=checked(economy_.balance(player_wallet_));
    s.bag_slots=config_.bag_slots;s.bag_count=static_cast<uint32_t>(bags_.size());
    view.items.reserve(bags_.size()*config_.bag_slots+eq::slot_count);
    auto append=[&](uint64_t id,std::string_view definition,uint32_t quantity,int32_t slot,int32_t bag_index,uint32_t cell){
        const auto d=checked(inventory_.get_definition(definition));
        nautilus_player_item row{};row.id=id;row.quantity=quantity;row.slot=slot;row.bag_index=bag_index;row.slot_index=cell;
        const int gear=gear_index(definition);
        row.target_slot=gear<0?-1:static_cast<int32_t>(gear_slots_[gear]);
        copy_text(row.definition_id,d.id);copy_text(row.name,d.name);copy_text(row.category,d.category);
        view.items.push_back(row);
    };
    for(uint32_t i=0;i<bags_.size();++i){
        const auto bag=checked(inventory_.get_snapshot(bags_[i]));
        s.bag_weight_g+=bag.weight_g;s.bag_max_weight_g+=bag.max_weight_g;s.bag_used+=static_cast<uint32_t>(bag.items.size());
        copy_text(s.bag_names[i],bag_names_[i]);
        for(const auto& row:bag.items)append(row.id,row.definition_id,row.quantity,NAUTILUS_BAG_ITEM,static_cast<int32_t>(i),row.slot_index);
    }
    // 实例 ID 来自 EquipmentManager；定义编号由成功的装备事务更新。
    for(size_t i=0;i<equipment.items.size();++i){
        const auto id=equipment.items[i];if(!id)continue;
        if(!worn_[i]||worn_[i]>gear_names.size())throw std::runtime_error("装备定义不一致");
        append(id,gear_names[worn_[i]-1],1,static_cast<int32_t>(i),-1,UINT32_MAX);
    }
    if(view.items.size()>std::numeric_limits<uint32_t>::max())throw std::runtime_error("物品快照过大");
    s.item_count=static_cast<uint32_t>(view.items.size());
    return view;
}
}
