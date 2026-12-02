#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace nautilus {
namespace {
using E=gamekit::inventory::InventoryError;
constexpr std::size_t max_buildings=128;
constexpr uint64_t max_building_id=9007199254740991ULL;
const char* building_item(uint32_t kind){return kind==NAUTILUS_BENCH?"nautilus_bench":"nautilus_cabin";}
bool valid_kind(uint32_t kind){return kind==NAUTILUS_BENCH||kind==NAUTILUS_CABIN;}
}
void Game::init_home(){init_resources();}
void Game::update_home(double dt){
    for(auto& r:resources_)r.ready=std::max(0.,r.ready-dt);
}
void Game::gather(uint32_t kind){
    nautilus_resource* best=nullptr;double nearest=config_.reach;
    for(auto& r:resources_)if(r.kind==kind&&r.ready==0){
        const auto d=distance(actors_[0].pose.p,r.p);
        if(d<=nearest){nearest=d;best=&r;}
    }
    if(!best){say(NAUTILUS_RESOURCE_MISSING);return;}
    collect_resource(*best);
}
// 挥动命中时检查前方可采集资源；沿用背包、恢复冷却与图鉴规则。
bool Game::gather_in_front(){
    if(height_>config_.charge_height)return false;
    const auto& pose=actors_[0].pose;
    nautilus_resource* best=nullptr;double nearest=config_.reach;
    for(auto& r:resources_)if(r.ready==0){
        const auto d=distance(pose.p,r.p);
        // 采集锥角为前方 90°，避免左键采到身后资源。
        if(d<=nearest&&(d<.001||dot(pose.f,toward(pose.p,r.p))>=0.7071067811865476)){
            nearest=d;best=&r;
        }
    }
    if(!best)return false;
    // 直接操作已选中的资源，不能回到按种类搜索（可能采错目标）。
    collect_resource(*best);return true;
}
void Game::collect_resource(nautilus_resource& resource){
    if(add_player(resource.kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone",1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    resource.ready=config_.resource_regrow_s;
    collection_mask_|=resource.kind==NAUTILUS_WOOD?NAUTILUS_FOUND_WOOD:NAUTILUS_FOUND_STONE;
    say(NAUTILUS_GATHERED);
}
void Game::craft(uint32_t kind){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    uint32_t wood=kind==NAUTILUS_BENCH?config_.bench_wood:config_.cabin_wood;
    uint32_t stone=kind==NAUTILUS_CABIN?config_.cabin_stone:0;
    if(player_item_count("nautilus_wood")<wood||player_item_count("nautilus_stone")<stone){say(NAUTILUS_NEED_MATERIALS);return;}
    std::vector<gamekit::inventory::InventorySnapshot> old;
    for(auto bag:bags_){
        auto snapshot=inventory_.get_snapshot(bag);
        if(!snapshot)throw std::runtime_error("craft inventory");
        old.push_back(std::move(snapshot.value));
    }
    // 保守容量规则：必须先能放入成品。预检原料后，添加成品与扣减原料之间不分配内存。
    // Inventory add 失败不改变背包；下列 remove 只操作已验证的不同定义和原有 ID。
    if(add_player(building_item(kind),1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    for(const auto& bag:old)for(const auto& i:bag.items){
        auto* remaining=i.definition_id=="nautilus_wood"?&wood:i.definition_id=="nautilus_stone"?&stone:nullptr;
        if(!remaining||!*remaining)continue;
        const auto n=std::min(*remaining,i.quantity);
        if(inventory_.remove(bag.id,i.id,n)!=E::none)throw std::runtime_error("craft invariant");
        *remaining-=n;
    }
    say(NAUTILUS_CRAFTED);
}
bool Game::can_place(Vec3 p,uint32_t kind) const{
    const auto r=building_radius(kind);
    if(water_at(p))return false;
    if(distance(p,Pose{}.p)<r+.5)return false;
    for(const auto& s:scenery_)if(distance(p,s.p)<s.radius_m+r+.1)return false;
    for(const auto& node:resources_)if(distance(p,node.p)<resource_radius(node.kind)+r+.1)return false;
    for(const auto& bush:bushes_)if(distance(p,bush.p)<.55+r)return false;
    for(const auto& b:buildings_)if(distance(p,b.p)<building_radius(b.kind)+r+.1)return false;
    return true;
}
void Game::place_building(uint32_t kind){
    if(!player_item_count(building_item(kind))){say(NAUTILUS_NEED_MATERIALS);return;}
    if(buildings_.size()>=max_buildings||next_building_id_>max_building_id){say(NAUTILUS_BUILDING_LIMIT);return;}
    auto pose=actors_[0].pose;
    advance(pose,2.5/config_.radius);
    if(distance(actors_[0].pose.p,pose.p)<building_radius(kind)+config_.player_radius_m||!can_place(pose.p,kind)){say(NAUTILUS_PLACE_BLOCKED);return;}
    // 先预留建筑存储；扣除成品后只执行不分配的值写入。
    buildings_.reserve(buildings_.size()+1);
    if(take_item(building_item(kind))){
        buildings_.push_back({pose.p,pose.f,next_building_id_++,kind,0});
        say(NAUTILUS_PLACED);
    }
}
void Game::remove_building(){
    auto best=buildings_.end();double nearest=config_.reach;
    for(auto i=buildings_.begin();i!=buildings_.end();++i){
        const auto d=distance(actors_[0].pose.p,i->p);
        if(d<=nearest){nearest=d;best=i;}
    }
    if(best==buildings_.end()){say(NAUTILUS_NO_BUILDING);return;}
    if(add_player(building_item(best->kind),1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    buildings_.erase(best);say(NAUTILUS_REMOVED);
}
nautilus_home_state Game::home_state() const{
    nautilus_home_state out{player_id_,planet_id_,environment_.state.day_fraction,player_item_count("nautilus_wood"),player_item_count("nautilus_stone"),
        player_item_count("nautilus_bench"),player_item_count("nautilus_cabin"),static_cast<uint32_t>(buildings_.size()),
        config_.bench_wood,config_.cabin_wood,config_.cabin_stone};
    return out;
}
bool Game::restore_buildings(const PlanetProgress& world){
    if(world.buildings.size()>max_buildings||!world.next_building_id||world.next_building_id>max_building_id+1)return false;
    for(const auto& b:world.buildings){
        if(b.reserved||!valid_kind(b.kind)||!b.id||b.id>=world.next_building_id||!valid_pose({b.p,b.f})||
            !can_place(b.p,b.kind)||distance(actors_[0].pose.p,b.p)<building_radius(b.kind)||
            std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& old){return old.id==b.id;}))return false;
        buildings_.push_back(b);
    }
    next_building_id_=world.next_building_id;return true;
}
}
