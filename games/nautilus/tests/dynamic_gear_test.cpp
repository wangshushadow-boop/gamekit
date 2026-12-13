#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <cmath>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace fs=std::filesystem;
static void write(const fs::path& path,const YAML::Node& document){
    std::ofstream out(path);
    out<<document;
    CHECK(out.good());
}
int main(int argc,char** argv){
    CHECK(argc==2);
    const fs::path root(argv[1]),fixture=root/"r3_dynamic_gear_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    const auto item_path=fixture/"config/items.yaml",definitions=fixture/"config/definitions";
    const auto inventory_path=definitions/"items/inventory.yaml",equipment_path=definitions/"items/equipment.yaml";
    const auto gear_path=definitions/"items/gear.yaml",weapon_path=definitions/"abilities/weapons.yaml";
    const auto moveset_path=definitions/"abilities/movesets.yaml",action_path=definitions/"abilities/actions.yaml";
    auto items=YAML::LoadFile(item_path.string());
    auto defaults=items["inventory"]["defaults"];
    defaults["starter_main_hand"]="nautilus_variant_24";
    defaults["starter_gear"]=2;
    defaults["starter_items"].push_back(YAML::Load("{id: extra_material, quantity: 3}"));
    auto inventory=YAML::LoadFile(inventory_path.string()),equipment=YAML::LoadFile(equipment_path.string());
    auto gear=YAML::LoadFile(gear_path.string()),weapons=YAML::LoadFile(weapon_path.string());
    auto movesets=YAML::LoadFile(moveset_path.string()),actions=YAML::LoadFile(action_path.string());
    auto catalog=gear["definitions"];
    inventory["definitions"].push_back(YAML::Load("{id: extra_material, extends: base_material, name: 测试材料, unit_weight_g: 10}"));
    movesets["definitions"].push_back(YAML::Load("{id: variant, extends: sword, primary: variant_light, heavy: variant_heavy}"));
    actions["definitions"].push_back(YAML::Load("{id: variant_light, extends: sword_attack_01, moveset: variant, next_action: ''}"));
    actions["definitions"].push_back(YAML::Load("{id: variant_heavy, extends: sword_heavy, moveset: variant}"));
    // 用已有定义组装新装备，保留主副手行为和外观，仅替换指定字段。
    for(int i=0;i<25;++i){
        const auto id="nautilus_variant_"+std::to_string(i);
        auto item=YAML::Load("{extends: nautilus_sword}");
        auto rule=YAML::Load("{extends: equipment.nautilus_sword, modifiers: [{attribute: attack, operation: add, value: 13}]}");
        auto entry=YAML::Load("{extends: nautilus_sword, starter_equip: false}");
        auto weapon=YAML::Load("{extends: nautilus_sword, capabilities: {attack: {moveset: variant, range_m: 3.2}}}");
        item["id"]=id;
        rule["id"]="equipment."+id;
        rule["item_definition_id"]=id;
        entry["id"]=id;
        entry["starter"]=i==24;
        weapon["id"]=id;
        weapon["occupies_off_hand"]=i==24;
        inventory["definitions"].push_back(item);
        equipment["definitions"].push_back(rule);
        catalog.push_back(entry);
        weapons["definitions"].push_back(weapon);
    }
    write(item_path,items);
    write(inventory_path,inventory);
    write(equipment_path,equipment);
    write(gear_path,gear);
    write(weapon_path,weapons);
    write(moveset_path,movesets);
    write(action_path,actions);
    auto local=GameHost::create_local(fixture,42,1,1,1,true);auto& universe=*local;
    auto& game=universe.local_surface();
    CHECK(game.gear_count()>32);
    uint32_t units=0;
    for(const auto& row:game.player_inventory().items)
        if(std::string_view(row.definition_id)=="extra_material")units+=row.quantity;
    CHECK(units==3);
    // 运行时只调整子模板的射程，错误引用必须被拒绝且保留上次提交的值。
    universe.apply_section("definitions.weapons[nautilus_variant_24].capabilities.attack.range_m","3.75",false);
    const auto rejects=[&](const char* path,const char* value){
        try{universe.apply_section(path,value,false);}catch(const std::exception&){return;}
        CHECK(false);
    };
    rejects("definitions.weapons[nautilus_variant_24].capabilities.attack.moveset","missing");
    rejects("definitions.actions[variant_light].next_action","missing");
    rejects("definitions.equipment[equipment.nautilus_variant_24].item_definition_id","missing");
    rejects("items.inventory.defaults.starter_items","[{id: missing, quantity: 1}]");
    for(const auto& row:game.player_inventory().items)if(std::string_view(row.definition_id)=="nautilus_variant_24"){CHECK(game.equip_item(row.id)==0);break;}
    uint32_t gears[NAUTILUS_SLOT_COUNT]{};game.read_equipped_gears(gears);
    CHECK(gears[0]>32);
    nautilus_gear_info info{};CHECK(game.gear_info(gears[0],info));
    CHECK(std::string_view(info.definition_id)=="nautilus_variant_24"&&std::string_view(info.visual)=="sword"&&info.heavy&&info.attack&&info.guard);
    CHECK(game.player_attributes().attack==13);
    // 末尾变体同时是双手武器：占用副手只暂停其输入与表现，不改变装备实例。
    CHECK(info.occupies_off_hand&&gears[1]==NAUTILUS_GEAR_SHIELD+1);
    std::vector<nautilus_actor_combat_frame> occupied(game.combat_actor_count());game.read_combat_actors(occupied);
    CHECK(occupied.front().secondary_gear==gears[0]&&occupied.front().secondary_binding==NAUTILUS_BIND_GUARD);
    CHECK(occupied.front().gears[1]==gears[1]);
    CHECK(game.submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);universe.update(20);
    CHECK(game.snapshot().stance==NAUTILUS_GUARD);
    CHECK(game.submit_input(0,0,0,0)==NAUTILUS_OK);universe.update(20);
    // 新增武器不改 C++ 即可独立攻击和格挡；移除盾牌验证主手来源。
    CHECK(game.unequip_slot(NAUTILUS_SLOT_OFF_HAND)==NAUTILUS_OK);
    CHECK(game.submit_input(0,0,NAUTILUS_INPUT_SECONDARY,0)==NAUTILUS_OK);universe.update(20);
    CHECK(game.snapshot().stance==NAUTILUS_GUARD);
    std::vector<nautilus_actor_combat_frame> frames(game.combat_actor_count());game.read_combat_actors(frames);
    CHECK(frames.front().guard_gear==gears[0]);
    CHECK(game.submit_input(0,0,0,0)==NAUTILUS_OK);universe.update(20);
    uint64_t equipped=0,spare=0;
    for(const auto& row:game.player_inventory().items)if(std::string_view(row.definition_id)==info.definition_id){
        if(row.slot==NAUTILUS_SLOT_MAIN_HAND)equipped=row.id;else spare=row.id;
    }
    CHECK(equipped&&spare&&equipped!=spare);
    CHECK(game.bind_quickslot_item(0,equipped)==NAUTILUS_OK&&game.bind_quickslot_item(1,spare)==NAUTILUS_OK);
    CHECK(game.instance_quickbar().slots[0]==equipped&&game.instance_quickbar().slots[1]==spare);
    CHECK(game.submit_input(0,0,0,NAUTILUS_QUICKSLOT_2)==NAUTILUS_OK);
    for(int i=0;i<40;++i)universe.update(20);
    CHECK(game.instance_quickbar().held==spare);
    CHECK(game.submit_input(0,0,0,NAUTILUS_PRIMARY_ACTION,UINT64_MAX)==NAUTILUS_OK);universe.update(20);
    CHECK(std::string_view(game.attack_state().action_id)=="variant_light"&&game.attack_state().gear==gears[0]);
    CHECK(std::abs(game.attack_state().debug.attack_range_m-3.75)<1e-6);
    for(int i=0;i<100&&game.attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)universe.update(20);
    const auto saved=universe.save();
    // 调整目录顺序，索引改变，但装备/两个同定义的实例引用必须仍正确。
    YAML::Node reordered(YAML::NodeType::Sequence);
    reordered.push_back(catalog[catalog.size()-1]);
    for(size_t i=0;i+1<catalog.size();++i)reordered.push_back(catalog[i]);
    gear["definitions"]=reordered;
    write(gear_path,gear);
    auto restored=GameHost::restore(fixture,saved);
    auto& restored_game=restored->local_surface();
    restored_game.read_equipped_gears(gears);
    CHECK(gears[0]==1&&restored_game.gear_info(gears[0],info)&&std::string_view(info.definition_id)=="nautilus_variant_24");
    auto bar=restored_game.instance_quickbar();
    CHECK(bar.slots[0]&&bar.slots[1]&&bar.slots[0]!=bar.slots[1]&&bar.held==bar.slots[1]);
    CHECK(restored_game.player_attributes().attack==13);
    uint64_t destination=0;for(const auto& p:restored->planets())if(p.data.status==NAUTILUS_UNCLAIMED){destination=p.data.planet_id;break;}
    CHECK(destination&&restored->travel(destination,NAUTILUS_VISIT)==NAUTILUS_OK);
    bar=restored->local_surface().instance_quickbar();CHECK(bar.slots[0]&&bar.slots[1]&&bar.slots[0]!=bar.slots[1]&&bar.held==bar.slots[1]);
    fs::remove_all(fixture);return 0;
}
