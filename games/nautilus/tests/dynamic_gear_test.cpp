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
static YAML::Node find_item(const YAML::Node& rows,const char* field,const char* id){
    for(const auto& row:rows)if(row[field].as<std::string>()==id)return row;
    throw std::runtime_error("缺少物品定义");
}
int main(int argc,char** argv){
    CHECK(argc==2);
    const fs::path root(argv[1]),fixture=root/"r3_dynamic_gear_fixture";
    fs::remove_all(fixture);fs::create_directories(fixture);
    fs::copy(root/"config",fixture/"config",fs::copy_options::recursive);
    const auto item_path=fixture/"config/items.yaml",battle_path=fixture/"config/battle.yaml";
    auto items=YAML::LoadFile(item_path.string()),battle=YAML::LoadFile(battle_path.string());
    auto defaults=items["inventory"]["defaults"];
    defaults["starter_main_hand"]="nautilus_variant_24";
    defaults["starter_gear"]=2;
    auto inventory=items["inventory"]["definitions"];
    auto equipment=items["equipment"]["definitions"];
    auto catalog=items["equipment"]["gear"];
    auto weapons=battle["combat"]["weapons"];
    find_item(catalog,"definition_id","nautilus_shield")["starter_equip"]=true;
    // 新增超过 32 位的武器定义，最后一把额外发放两件并作为初始主手。
    for(int i=0;i<25;++i){
        const auto id="nautilus_variant_"+std::to_string(i);
        auto item=YAML::Clone(find_item(inventory,"id","nautilus_sword"));
        auto rule=YAML::Clone(find_item(equipment,"item_definition_id","nautilus_sword"));
        auto gear=YAML::Clone(find_item(catalog,"definition_id","nautilus_sword"));
        auto weapon=YAML::Clone(find_item(weapons,"item_id","nautilus_sword"));
        item["id"]=id;
        rule["id"]="equipment."+id;
        rule["item_definition_id"]=id;
        rule["modifiers"][0]["value"]=13;
        gear["definition_id"]=id;
        gear["starter"]=i==24;
        gear["starter_equip"]=false;
        weapon["item_id"]=id;
        weapon["occupies_off_hand"]=i==24;
        weapon["capabilities"]["attack"]["range_m"]=3.2;
        inventory.push_back(item);
        equipment.push_back(rule);
        catalog.push_back(gear);
        weapons.push_back(weapon);
    }
    write(item_path,items);
    write(battle_path,battle);
    auto local=GameHost::create_local(fixture,42,1,1,NAUTILUS_FOREST,true);auto& universe=*local;
    auto& game=universe.local_surface();
    CHECK(game.gear_count()>32);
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
    CHECK(std::string_view(game.attack_state().action_id)=="sword_attack_01"&&game.attack_state().gear==gears[0]);
    CHECK(std::abs(game.attack_state().debug.attack_range_m-3.2)<1e-6);
    for(int i=0;i<100&&game.attack_state().stage!=NAUTILUS_ATTACK_IDLE;++i)universe.update(20);
    const auto saved=universe.save();
    // 调整目录顺序，索引改变，但装备/两个同定义的实例引用必须仍正确。
    YAML::Node reordered(YAML::NodeType::Sequence);
    reordered.push_back(catalog[catalog.size()-1]);
    for(size_t i=0;i+1<catalog.size();++i)reordered.push_back(catalog[i]);
    items["equipment"]["gear"]=reordered;
    write(item_path,items);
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
