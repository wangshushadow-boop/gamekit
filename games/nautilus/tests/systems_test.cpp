#include "nautilus/rules/nautilus_config.hpp"
#include "nautilus/ecs/systems/inventory_system.hpp"
#include "nautilus/ecs/systems/economy_system.hpp"
#include "nautilus/ecs/systems/combat_system.hpp"
#include "nautilus/ecs/systems/npc_system.hpp"
#include "gamekit/character/template_loader.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <utility>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace ch=gamekit::character;
namespace inv=gamekit::inventory;
int main(int argc,char** argv){
    CHECK(argc==2);
    const auto root=std::filesystem::path(argv[1]);
    const auto config=load_config(root/"world.yaml");
    ch::CharacterManager characters;
    auto definition=ch::load_template(root/"config/actors/characters/player.yaml");
    CHECK(definition);
    CHECK(characters.register_template(std::move(definition.value))==ch::CharacterError::none);
    InventorySystem inventory(characters,config);
    EconomySystem economy;
    inventory.load_templates(root);
    economy.load_catalog(root);economy.create_merchant(config);
    inventory.create_merchant();
    ch::CharacterId actor=1;
    CHECK(characters.create(actor,"nautilus_player")==ch::CharacterError::none);
    CHECK(inventory.create_actor_bags(actor,config.bag_count));
    const auto wallet=economy.create_wallet(config.player_gold);
    CHECK(inventory.give(actor,"nautilus_sword",1)==inv::InventoryError::none);
    const auto original=inventory.view(actor,economy.balance(wallet));
    CHECK(original.items.size()==1);
    const auto sword=original.items.front().id;
    // 无效槽位不得改变物品归属；成功装备后重复选择不得产生额外修改。
    CHECK(inventory.equip_bag_item(actor,sword,NAUTILUS_SLOT_HEAD)==NAUTILUS_DENIED);
    CHECK(inventory.view(actor,economy.balance(wallet)).items.front().id==sword);
    bool changed=false;
    CHECK(inventory.equip_definition(actor,NAUTILUS_GEAR_SWORD,changed)&&changed);
    CHECK(inventory.equip_definition(actor,NAUTILUS_GEAR_SWORD,changed)&&!changed);
    CHECK(inventory.worn_for(actor,NAUTILUS_SLOT_MAIN_HAND)==NAUTILUS_GEAR_SWORD+1);
    // 临时回收容器跨角色实例重生仍保持原始装备实例 ID 和修正。
    const auto recovery=inventory.release_for_respawn(actor);
    CHECK(characters.destroy(actor)==ch::CharacterError::none);
    actor=2;
    CHECK(characters.create(actor,"nautilus_player")==ch::CharacterError::none);
    inventory.restore_after_respawn(actor,recovery);
    const auto restored=inventory.view(actor,economy.balance(wallet));
    CHECK(restored.items.size()==1&&restored.items.front().id==sword);
    CHECK(restored.items.front().slot==NAUTILUS_SLOT_MAIN_HAND);
    CHECK(characters.get_snapshot(actor).value.effective_attributes.at("attack")==8);
    // 交易前后金币与库存同时提交，重复购买钢制工具不应再次扣款。
    const auto before=economy.shop(inventory,actor,wallet,true);
    CHECK(economy.trade_actor(inventory,actor,wallet,NAUTILUS_BUY_TOOL)==NAUTILUS_TRADE_DONE);
    const auto after=economy.shop(inventory,actor,wallet,true);
    CHECK(after.gold+before.tool_price==before.gold);
    CHECK(after.merchant_gold==before.merchant_gold+before.tool_price);
    CHECK(after.merchant_tool_stock+1==before.merchant_tool_stock&&after.tool_owned==1);
    CHECK(economy.trade_actor(inventory,actor,wallet,NAUTILUS_BUY_TOOL)==NAUTILUS_TOOL_OWNED);
    CHECK(economy.balance(wallet)==after.gold);
    CHECK(inventory.rename_bag(actor,1,"材料")==NAUTILUS_OK);
    CharacterData saved;
    inventory.capture(actor,saved);
    CHECK(saved.bag_names[1]=="材料"&&!saved.stacks.empty());
    // 检查对外提供的两种射程，事件队列保持上限并按序消费。
    CombatSystem combat(42);
    combat.load_rules(root);
    CHECK(combat.range(false)>0&&combat.range(true)>combat.range(false));
    for(int i=0;i<260;++i)combat.record_impact({});
    std::array<nautilus_impact,256> impacts{};
    CHECK(combat.read_impacts(impacts)==256);
    CHECK(impacts.front().event_id==5&&impacts.back().event_id==260);
    CHECK(combat.read_impacts(impacts)==0);
    NpcSystem npc;
    npc.load_rules(root);
    CHECK(npc.choose_rabbit_action(false,false)==0);
    CHECK(npc.choose_rabbit_action(true,false)==1);
    CHECK(npc.choose_rabbit_action(true,true)==2);
    return 0;
}
