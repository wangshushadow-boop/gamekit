#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace nautilus {
namespace {
using E=gamekit::inventory::InventoryError;
constexpr std::size_t max_buildings=128;
constexpr size_t max_bushes=4096;
constexpr uint64_t max_friendship=9007199254740991ULL; // 客户端可精确表示的整数上限
constexpr uint64_t max_building_id=9007199254740991ULL;
const char* building_item(uint32_t kind){return kind==NAUTILUS_BENCH?"nautilus_bench":"nautilus_cabin";}
bool valid_kind(uint32_t kind){return kind==NAUTILUS_BENCH||kind==NAUTILUS_CABIN;}
}
void Game::interact(){
    const auto& player=actors_[0];const auto& rabbit=actors_[1];
    if(rabbit.mode!=NAUTILUS_REST&&distance(player.pose.p,rabbit.pose.p)<config_.reach&&berries()){
        if(take_berry()){friendship_=std::min(friendship_+1,max_friendship);say(NAUTILUS_FED);}return;
    }
    auto it=std::find_if(bushes_.begin(),bushes_.end(),[&](const auto& b){return b.ready==0&&distance(player.pose.p,b.p)<config_.reach;});
    if(it==bushes_.end()){say(NAUTILUS_NO_FRUIT);return;}
    if(!add_berry()){say(NAUTILUS_BAG_FULL);return;}
    it->ready=config_.regrow;collection_mask_|=NAUTILUS_FOUND_BERRY;say(NAUTILUS_COLLECTED);
}
void Game::plant(){
    if(!berries()&&!player_item_count("nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=actors_[0].pose.p;
    const bool near_building=std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return distance(p,b.p)<building_radius(b.kind)+.55;});
    if(water_at(p)||near_building||std::any_of(bushes_.begin(),bushes_.end(),[&](const auto& b){return distance(p,b.p)<1.3;})){say(NAUTILUS_TOO_CLOSE);return;}
    if(bushes_.size()>=max_bushes){say(NAUTILUS_GARDEN_FULL);return;}
    // 先预留内存再消耗物品，失败不会丢失浆果。
    bushes_.reserve(bushes_.size()+1);
    if(take_item("nautilus_seed")||take_berry()){bushes_.push_back({p,config_.regrow});say(NAUTILUS_PLANTED);}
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
// 出手和落刀共用前方 90° 的采集范围。
bool Game::can_gather_resource(const nautilus_resource& resource) const{
    if(resource.ready>0||player_actor().height_>config_.charge_height)return false;
    const auto& pose=actors_[0].pose;
    const double d=distance(pose.p,resource.p);
    return d<=config_.reach&&(d<.001||dot(pose.f,toward(pose.p,resource.p))>=0.7071067811865476);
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
    say(inventory_system_.craft(wood,stone,building_item(kind)));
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
