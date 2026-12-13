#include "character_checks.hpp"
#include "gamekit/character/template_loader.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
using namespace nautilus::test;

static void check_full_bag(const std::filesystem::path& root){
    namespace ch=gamekit::character;
    const auto config=load_config(root/"world.yaml");
    ch::CharacterManager characters;
    auto definition=ch::load_template(root/"config/actors/characters/player.yaml");
    CHECK(definition&&characters.register_template(std::move(definition.value))==ch::CharacterError::none);
    constexpr ActorId actor=11;
    CHECK(characters.create(actor,"nautilus_player")==ch::CharacterError::none);
    InventorySystem inventory(characters,config);
    inventory.load_templates(root);
    CHECK(inventory.create_actor_bags(actor,2,1));
    CHECK(inventory.give(actor,"nautilus_tool",2)==gamekit::inventory::InventoryError::slots_full);
    for(int i=0;i<2;++i)CHECK(inventory.give(actor,"nautilus_tool")==gamekit::inventory::InventoryError::none);
    CharacterData before;
    before.entity_id=actor;
    inventory.capture(actor,before);
    CHECK(before.stacks.size()==2);
    const auto revision=inventory.revision();
    unsigned events=0;
    inventory.set_mutation_sink([&](auto...){++events;});
    // 自动寻找空格时目标包已满。原格重放也不应产生变更。
    const auto item=before.stacks.front().item_id;
    CHECK(inventory.move_item(actor,item,1,UINT32_MAX)==NAUTILUS_DENIED);
    CHECK(inventory.move_item(actor,item,0,0)==NAUTILUS_OK);
    auto rejected=before;
    rejected.bag_names[0]="覆盖";
    CHECK(!inventory.restore_loadout(actor,rejected,rejected.quickslots));
    CHECK(inventory.revision()==revision&&events==0);
    auto after=before;
    inventory.capture(actor,after);
    same_assets(before,after);
}

int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root=argv[1];
    check_full_bag(root);
    constexpr uint64_t character=11;
    auto world=GameHost::create_local(root,42,character,22,NAUTILUS_FOREST,true);
    auto& scene=world->local_surface();
    auto revision=scene.inventory_revision();
    const auto inventory=scene.player_inventory();
    CHECK(scene.inventory_revision()==revision);
    CHECK(scene.rename_bag(1,"备用")==NAUTILUS_OK&&scene.inventory_revision()==++revision);
    CHECK(scene.rename_bag(1,"备用")==NAUTILUS_OK&&scene.inventory_revision()==revision);
    CHECK(scene.rename_bag(UINT32_MAX,"bad")==NAUTILUS_INVALID_ARGUMENT&&scene.inventory_revision()==revision);

    uint64_t bow=0,sword=0;
    for(const auto& row:inventory.items){
        if(std::string_view(row.definition_id)=="nautilus_bow")bow=row.id;
        if(std::string_view(row.definition_id)=="nautilus_sword")sword=row.id;
    }
    CHECK(bow&&sword&&scene.bind_quickslot_item(0,bow)==NAUTILUS_OK);
    CHECK(scene.bind_quickslot_item(1,sword)==NAUTILUS_OK);
    const auto initial=world->capture_character(character);
    CHECK(scene.equip_item(bow)==NAUTILUS_OK&&scene.inventory_revision()==++revision);
    CHECK(scene.move_item(sword,1,7)==NAUTILUS_OK&&scene.inventory_revision()==++revision);
    // 卸到兼容装备所在格，两个实例交换位置，快捷栏跟随实例。
    CHECK(scene.unequip_slot(NAUTILUS_SLOT_MAIN_HAND,1,7)==NAUTILUS_OK&&scene.inventory_revision()==++revision);
    const auto saved=world->capture_character(character);
    CHECK(instances(initial)==instances(saved)&&saved.quickslots==initial.quickslots);
    CHECK(saved.quickslots[0]==bow&&saved.quickslots[1]==sword);
    CHECK(std::ranges::any_of(saved.stacks,[&](const auto& row){
        return row.item_id==bow&&row.bag_index==1&&row.slot_index==7;
    }));
    CHECK(std::ranges::any_of(saved.equipped,[&](const auto& row){
        return row.item_id==sword&&row.slot==NAUTILUS_SLOT_MAIN_HAND;
    }));
    CHECK(scene.equip_item(UINT64_MAX)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(scene.equip_item(bow,NAUTILUS_SLOT_HEAD)==NAUTILUS_DENIED);
    CHECK(scene.move_item(bow,1,saved.bag_slots)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(scene.move_item(sword,0,0)==NAUTILUS_INVALID_ARGUMENT);
    CHECK(scene.inventory_revision()==revision);
    same_assets(saved,world->capture_character(character));
    const auto restored=GameHost::restore(root,world->save());
    same_assets(saved,restored->capture_character(character));
    const auto quickbar=restored->local_surface().instance_quickbar();
    CHECK(quickbar.held==sword&&quickbar.slots[0]==bow&&quickbar.slots[1]==sword);
}
