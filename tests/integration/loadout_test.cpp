#include "gamekit/composition/loadouts.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <algorithm>
using namespace gamekit;
constexpr uint32_t hand=0,head=1;
using E=composition::EquipmentError;

using O=equipment::ModifierOperation;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
int main(){
    character::CharacterManager characters;
    inventory::InventoryManager bags;
    composition::Loadouts eq(characters,bags);
    const equipment::Layout layout{{"main_hand",{"weapon","tool"}},{"head",{"armor"}}};
    CHECK(eq.apply_config(layout)==E::none);
    character::CharacterDefinition d;d.id="soldier";d.name="士兵";d.attributes.set("attack",12);d.attributes.set("defense",5);
    CHECK(characters.register_template(d)==character::CharacterError::none);
    using IE=inventory::InventoryError;
    CHECK(bags.register_template({1,"iron_sword","铁剑","weapon",1,1500})==IE::none);
    CHECK(bags.register_template({1,"steel_sword","钢剑","weapon",1,2000})==IE::none);
    CHECK(bags.register_template({1,"iron_helmet","铁盔","armor",1,1000})==IE::none);
    CHECK(bags.register_template({1,"bread","面包","food",20,200})==IE::none);
    CHECK(bags.register_template({1,"bad","异常装备","weapon",1,1})==IE::none);
    CHECK(eq.register_template({1,"eq.iron","iron_sword","main_hand",{{"attack",O::add,8}}})==E::none);
    CHECK(eq.register_template({1,"eq.steel","steel_sword","main_hand",{{"attack",O::add,15}}})==E::none);
    CHECK(eq.register_template({1,"eq.helmet","iron_helmet","head",{{"defense",O::add,5}}})==E::none);
    CHECK(eq.register_template({1,"eq.bad","bad","main_hand",{{"attack",O::multiply,std::numeric_limits<float>::max()}}})==E::none);
    CHECK(eq.register_template({1,"eq.food","bread","main_hand",{}})==E::incompatible_slot);
    CHECK(eq.register_template({1,"eq.other","iron_sword","main_hand",{}})==E::duplicate_definition);
    CHECK(bags.register_template({1,"hammer","建造锤","tool",1,650})==IE::none);
    CHECK(eq.register_template({1,"eq.hammer_head","hammer","head",{}})==E::incompatible_slot);
    CHECK(eq.register_template({1,"eq.hammer","hammer","main_hand",{}})==E::none);
    constexpr character::CharacterId id=1,other_character=2,id2=3;
    CHECK(characters.create(id,"soldier")==character::CharacterError::none);
    auto bag=bags.create(2,5000).value;
    CHECK(eq.attach(id,bag)==E::none);
    CHECK(eq.attach(id,bag)==E::already_attached);
    CHECK(characters.destroy(id)==character::CharacterError::invalid_state);
    CHECK(bags.destroy(bag)==IE::invalid_argument);
    composition::Loadouts other_manager(characters,bags);
    CHECK(other_manager.apply_config(layout)==E::none);
    CHECK(other_manager.attach(id,bag)==E::already_attached);
    CHECK(characters.create(other_character,"soldier")==character::CharacterError::none);
    CHECK(other_manager.attach(other_character,bag)==E::already_attached);
    auto item_id=[&](std::string_view definition){
        auto s=bags.get_snapshot(bag).value;
        for(const auto& i:s.items)if(i.definition_id==definition)return i.id;
        return inventory::ItemId{0};
    };
    auto attack=[&]{return characters.get_snapshot(id).value.effective_attributes.at("attack");};
    CHECK(bags.add(bag,"iron_sword",1)==IE::none);
    CHECK(bags.add(bag,"steel_sword",1)==IE::none);
    auto iron=item_id("iron_sword"),steel=item_id("steel_sword");
    CHECK(eq.equip(id,head,iron)==E::incompatible_slot);
    CHECK(eq.equip(id,hand,iron)==E::none && attack()==20);
    equipment::EquipmentDefinition updated{1,"eq.iron","iron_sword","main_hand",{{"attack",O::add,9}}};
    CHECK(eq.validate_config(updated)==E::none&&attack()==20);
    CHECK(eq.apply_config(updated)==E::none&&attack()==21);
    updated.modifiers.front().attribute="unknown";
    CHECK(eq.validate_config(updated)==E::character_rejected&&attack()==21);
    CHECK(eq.apply_config(updated)==E::character_rejected&&attack()==21);
    updated.modifiers.front()={"attack",O::add,8};
    CHECK(eq.apply_config(updated)==E::none&&attack()==20);
    CHECK(item_id("iron_sword")==0 && eq.get_loadout(id).value.slots[hand].item==iron);
    CHECK(eq.equip(id,hand,steel)==E::slot_occupied);
    CHECK(bags.add(bag,"bread",1)==IE::none);
    CHECK(eq.unequip(id,hand)==E::slots_full && attack()==20);
    CHECK(eq.get_loadout(id).value.slots[hand].item==iron && item_id("steel_sword")==steel);
    // 背包满时双向换装仍可成功，原 ID 保留。
    CHECK(eq.swap(id,hand,steel)==E::none && attack()==27);
    CHECK(item_id("iron_sword")==iron && eq.get_loadout(id).value.slots[hand].item==steel);
    CHECK(eq.swap(id,hand,iron)==E::none && attack()==20);
    CHECK(bags.remove(bag,item_id("bread"),1)==IE::none);
    CHECK(bags.add(bag,"bad",1)==IE::none);
    auto bad=item_id("bad");
    const auto before=bags.get_snapshot(bag).value;
    CHECK(eq.swap(id,hand,bad)==E::character_rejected);
    CHECK(attack()==20 && item_id("bad")==bad && eq.get_loadout(id).value.slots[hand].item==iron);
    CHECK(bags.get_snapshot(bag).value.weight_g==before.weight_g);
    CHECK(bags.remove(bag,bad,1)==IE::none);
    CHECK(eq.unequip(id,hand)==E::none && attack()==12 && item_id("iron_sword")==iron);
    for(int i=0;i<100;++i){CHECK(eq.equip(id,hand,iron)==E::none);CHECK(eq.unequip(id,hand)==E::none && attack()==12);}
    CHECK(bags.remove(bag,steel,1)==IE::none);
    CHECK(bags.add(bag,"iron_helmet",1)==IE::none);
    auto helmet=item_id("iron_helmet");
    CHECK(eq.equip(id,head,helmet)==E::none);
    CHECK(characters.get_snapshot(id).value.effective_attributes.at("defense")==10);
    CHECK(eq.equip(id,hand,iron)==E::none);
    CHECK(eq.detach(id)==E::not_empty);
    CHECK(eq.unequip(id,head)==E::none);
    CHECK(characters.get_snapshot(id).value.effective_attributes.at("defense")==5 && attack()==20);
    CHECK(eq.unequip(id,hand)==E::none && attack()==12);
    CHECK(eq.detach(id)==E::none && eq.empty());
    // 来自另一背包高编号格的装备，换下物品必须回到同一格。
    auto alt=bags.create(30,10000).value;
    CHECK(eq.attach(id,bag)==E::none);
    CHECK(eq.equip(id,hand,iron)==E::none);
    CHECK(bags.add_at(alt,"steel_sword",1,24)==IE::none);
    const auto new_steel=bags.get_snapshot(alt).value.items[0].id;
    CHECK(eq.equip_from(id,hand,alt,new_steel)==E::none&&attack()==27);
    CHECK(bags.get_snapshot(alt).value.items[0].id==iron&&bags.get_snapshot(alt).value.items[0].slot_index==24);
    CHECK(eq.unequip_to(id,hand,alt,29)==E::none&&attack()==12);
    CHECK(bags.get_snapshot(alt).value.items.back().id==new_steel&&bags.get_snapshot(alt).value.items.back().slot_index==29);
    CHECK(eq.detach(id)==E::none);
    // 重量不足的卸下必须保留属性、物品归属。
    CHECK(characters.create(id2,"soldier")==character::CharacterError::none);
    auto bag2=bags.create(3,2000).value;
    CHECK(eq.attach(id2,bag2)==E::none);
    CHECK(bags.add(bag2,"iron_sword",1)==IE::none);
    auto second=bags.get_snapshot(bag2).value.items[0].id;
    CHECK(eq.equip(id2,hand,second)==E::none);
    CHECK(bags.add(bag2,"steel_sword",1)==IE::none);
    CHECK(eq.unequip(id2,hand)==E::weight_limit);
    CHECK(eq.get_loadout(id2).value.slots[hand].item==second);
    CHECK(characters.get_snapshot(id2).value.effective_attributes.at("attack")==20);
    CHECK(bags.remove(bag2,bags.get_snapshot(bag2).value.items[0].id,1)==IE::none);
    CHECK(eq.unequip(id2,hand)==E::none && eq.detach(id2)==E::none);
    // 保留容器禁止普通接口直接增删和转移。
    auto reserved=bags.create_reserved(1,5000).value;
    CHECK(bags.add(reserved,"iron_sword",1)==IE::invalid_argument);
    CHECK(bags.transfer(bag,reserved,iron,1).error==IE::invalid_argument);
    CHECK(bags.destroy(reserved)==IE::invalid_argument);
    CHECK(bags.destroy_reserved(reserved)==IE::none);
    std::cout<<"equipment core passed\n";
}
