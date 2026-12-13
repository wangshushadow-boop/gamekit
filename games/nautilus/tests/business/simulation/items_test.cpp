#include "nautilus/business/simulation/items.hpp"
#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/rules/character_config.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include <cstdlib>
#include <iostream>

using namespace nautilus;
namespace items=business::simulation::items;
namespace inv=gamekit::inventory;
using E=inv::InventoryError;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

static void check_plan(){
    inv::InventoryManager inventory;
    CHECK(inventory.register_template({1,"wood","木材","material",5,10})==E::none);
    CHECK(inventory.register_template({1,"kit","套件","building",1,50})==E::none);
    const auto a=inventory.create(1,50).value,b=inventory.create(1,50).value;
    CHECK(inventory.add(a,"wood",5)==E::none&&inventory.add(b,"wood",5)==E::none);
    CHECK(inventory.reserve(42,a,"wood",4)==E::none);
    const items::InventoryView view{11,7,{inventory.get_snapshot(a).value,inventory.get_snapshot(b).value},{}};
    const auto lookup=[&](std::string_view id){return inventory.config(id);};
    const items::Material costs[]={{"wood",1},{"wood",5}};
    const items::Changes changes{costs,items::Material{"kit",1}};
    const auto watermark=inventory.next_item_id();
    CHECK(!items::plan_items(view,changes,6,lookup));
    const items::Material missing[]={{"wood",7}};
    CHECK(items::plan_items(view,{missing,{}},7).error==E::insufficient_quantity);
    CHECK(items::plan_items(view,{{},items::Material{"kit",1}},7,lookup).error==E::weight_limit);
    const auto plan=items::plan_items(view,changes,7,lookup);
    CHECK(plan&&plan.value.current(11,7)&&!plan.value.current(12,7)&&!plan.value.current(11,8));
    CHECK(plan.value.debits.size()==2&&plan.value.debits[0].quantity==1&&plan.value.debits[1].quantity==5);
    CHECK(plan.value.delivery&&plan.value.delivery->bag==b);
    CHECK(inventory.next_item_id()==watermark&&inventory.reservation(42).value.remaining==4);
    CHECK(inventory.get_snapshot(b).value.items.front().quantity==5);
}

static void check_rollback(const std::filesystem::path& root){
    namespace ch=gamekit::character;
    const auto config=load_game_config(root);
    ch::CharacterManager characters;
    auto definition=load_actor_definitions(root).at("nautilus_player");
    CHECK(characters.register_template(std::move(definition.stats))==ch::CharacterError::none);
    constexpr ActorId actor=11;
    CHECK(characters.create(actor,"nautilus_player")==ch::CharacterError::none);
    InventorySystem inventory(characters,config);
    inventory.load_templates(root);
    CHECK(inventory.create_actor_bags(actor,1,2,1200));
    CHECK(inventory.give(actor,"nautilus_axe")==E::none);
    const auto axe=inventory.inventory_view(actor).bags[0].items[0].id;
    CHECK(inventory.equip_bag_item(actor,axe,NAUTILUS_SLOT_MAIN_HAND)==NAUTILUS_OK);
    CHECK(inventory.give(actor,"nautilus_tool")==E::none);
    CHECK(inventory.give(actor,"nautilus_wood",2)==E::none);
    const auto before=inventory.inventory_view(actor);
    const auto stats=characters.get_snapshot(actor).value;
    const auto version=inventory.revision();
    unsigned events=0;
    inventory.set_mutation_sink([&](auto...){++events;});
    // 背包恰有两格。主手换回的斧头比取出的工具更重，整笔交换必须撤销。
    const auto tool=before.bags[0].items[0].id;
    CHECK(inventory.equip_bag_item(actor,tool,NAUTILUS_SLOT_MAIN_HAND)==NAUTILUS_DENIED);
    CHECK(inventory.give(actor,"nautilus_seed")==E::slots_full);
    CHECK(inventory.craft(actor,{"heavy",{{"nautilus_wood",2}},{{"nautilus_axe",1}}})==NAUTILUS_BAG_FULL);
    const items::Material costs[]={{"nautilus_tool",1},{"nautilus_wood",2}};
    CHECK(inventory.has_materials(actor,costs));
    CHECK(!inventory.consume_materials(actor,costs,[]{return false;}));
    const auto after=inventory.inventory_view(actor);
    CHECK(version==inventory.revision()&&after.revision==before.revision&&events==0);
    CHECK(after.equipped==before.equipped&&after.equipped[NAUTILUS_SLOT_MAIN_HAND].item==axe);
    CHECK(after.bags[0].items.size()==2&&after.bags[0].weight_g==before.bags[0].weight_g);
    for(const auto& item:before.bags[0].items){
        const auto* row=after.bags[0].find_item(item.id);
        CHECK(row&&row->quantity==item.quantity&&row->slot_index==item.slot_index);
    }
    CHECK(characters.get_snapshot(actor).value.effective_attributes.entries()==stats.effective_attributes.entries());
    CHECK(inventory.consume_materials(actor,costs)&&events==2);
    CHECK(inventory.inventory_view(actor).bags[0].items.empty());
    CHECK(inventory.give(actor,"nautilus_wood",4)==E::none);
    CHECK(inventory.craft(actor,{"light",{{"nautilus_wood",4}},{{"nautilus_tool",1}}})==NAUTILUS_CRAFTED);
    CHECK(inventory.owned_count(actor,"nautilus_tool")==1&&inventory.owned_count(actor,"nautilus_wood")==0);
}

int main(int argc,char** argv){
    CHECK(argc==2);
    check_plan();
    check_rollback(argv[1]);
}
