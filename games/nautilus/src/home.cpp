#include "nautilus/systems/world_system.hpp"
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
void WorldSystem::interact(){
    const auto& player=actors_[0];const auto& rabbit=actors_[1];
    if(rabbit.mode!=NAUTILUS_REST&&distance(player.pose.p,rabbit.pose.p)<config_.reach&&assets_.berries()){
        if(assets_.take_berry()){friendship_=std::min(friendship_+1,max_friendship);say(NAUTILUS_FED);}return;
    }
    auto it=bushes_.end();
    for(auto i:spatial_system_.bushes_near(player.pose.p,config_.reach,bushes_.size()))if(bushes_[i].ready==0&&distance(player.pose.p,bushes_[i].p)<config_.reach){it=bushes_.begin()+i;break;}
    if(it==bushes_.end()){say(NAUTILUS_NO_FRUIT);return;}
    active_bushes_.reserve(active_bushes_.size()+1);
    if(!assets_.add_berry()){say(NAUTILUS_BAG_FULL);return;}
    it->ready=config_.regrow;active_bushes_.push_back(size_t(it-bushes_.begin()));collection_mask_|=NAUTILUS_FOUND_BERRY;say(NAUTILUS_COLLECTED);
}
void WorldSystem::plant(){
    if(!assets_.berries()&&!assets_.player_item_count("nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=actors_[0].pose.p;
    const bool near_building=std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return distance(p,b.p)<building_radius(b.kind)+.55;});
    if(water_at(p)||near_building||std::any_of(bushes_.begin(),bushes_.end(),[&](const auto& b){return distance(p,b.p)<1.3;})){say(NAUTILUS_TOO_CLOSE);return;}
    if(bushes_.size()>=max_bushes){say(NAUTILUS_GARDEN_FULL);return;}
    // 先预留内存再消耗物品，失败不会丢失浆果。
    bushes_.reserve(bushes_.size()+1);active_bushes_.reserve(active_bushes_.size()+1);
    if(assets_.take_item("nautilus_seed")||assets_.take_berry()){
        bushes_.push_back({p,config_.regrow});active_bushes_.push_back(bushes_.size()-1);
        spatial_system_.append_bush(bushes_.size()-1,p);
        say(NAUTILUS_PLANTED);
    }
}
void WorldSystem::initialize(){
    if(!resources_.empty()||!bushes_.empty()||!scenery_.empty())throw std::logic_error("world already initialized");
    bushes_.push_back({place(0,-1.7,config_.radius).p,0});
    rock_=place(4,-9,config_.radius).p;home_=place(-3,-2,config_.radius).p;
    init_resources();init_scenery();
}
void WorldSystem::update_home(double dt){
    // 保留每 20ms 的冷却精度；不扫描已经成熟的资源。
    for(auto i:active_resources_)resources_[i].ready=std::max(0.,resources_[i].ready-dt);
    std::erase_if(active_resources_,[&](size_t i){return resources_[i].ready==0;});
}
// 冷却队列属于世界资源，而不是空间索引。
void WorldSystem::rebuild_spatial(){
    spatial_system_.rebuild(actors_,bushes_,resources_);
    active_bushes_.clear();active_resources_.clear();
    for(size_t i=0;i<bushes_.size();++i)if(bushes_[i].ready>0)active_bushes_.push_back(i);
    for(size_t i=0;i<resources_.size();++i)if(resources_[i].ready>0)active_resources_.push_back(i);
}
void WorldSystem::advance_cooldowns(double dt,double growth){
    if(!scheduler_.config().active_cooldowns){
        for(auto& bush:bushes_)bush.ready=std::max(0.,bush.ready-dt*growth);
        for(auto& resource:resources_)resource.ready=std::max(0.,resource.ready-dt);
        std::erase_if(active_bushes_,[&](size_t i){return bushes_[i].ready==0;});
        std::erase_if(active_resources_,[&](size_t i){return resources_[i].ready==0;});
        return;
    }
    for(auto i:active_bushes_)bushes_[i].ready=std::max(0.,bushes_[i].ready-dt*growth);
    std::erase_if(active_bushes_,[&](size_t i){return bushes_[i].ready==0;});
    update_home(dt);
}
void WorldSystem::gather(uint32_t kind){
    nautilus_resource* best=nullptr;double nearest=config_.reach;
    for(auto i:spatial_system_.resources_near(actors_[0].pose.p,config_.reach,resources_.size())){
        auto& r=resources_[i];if(r.kind!=kind||r.ready!=0)continue;
        const auto d=distance(actors_[0].pose.p,r.p);
        if(d<=nearest){nearest=d;best=&r;}
    }
    if(!best){say(NAUTILUS_RESOURCE_MISSING);return;}
    collect_resource(size_t(best-resources_.data()));
}
// 出手和落刀共用前方 90° 的采集范围。
bool WorldSystem::can_gather_resource(const nautilus_resource& resource) const{
    if(resource.ready>0||actors_.player().height_>config_.charge_height)return false;
    const auto& pose=actors_[0].pose;
    const double d=distance(pose.p,resource.p);
    return d<=config_.reach&&(d<.001||dot(pose.f,toward(pose.p,resource.p))>=0.7071067811865476);
}
void WorldSystem::collect_resource(size_t index){
    if(index>=resources_.size()||resources_[index].ready!=0)return;
    auto& resource=resources_[index];
    active_resources_.reserve(active_resources_.size()+1);
    if(assets_.add_player(resource.kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone",1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    resource.ready=config_.resource_regrow_s;
    active_resources_.push_back(index);
    collection_mask_|=resource.kind==NAUTILUS_WOOD?NAUTILUS_FOUND_WOOD:NAUTILUS_FOUND_STONE;
    say(NAUTILUS_GATHERED);
}
void WorldSystem::craft(uint32_t kind){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    uint32_t wood=kind==NAUTILUS_BENCH?config_.bench_wood:config_.cabin_wood;
    uint32_t stone=kind==NAUTILUS_CABIN?config_.cabin_stone:0;
    say(assets_.craft(wood,stone,building_item(kind)));
}
bool WorldSystem::can_place(Vec3 p,uint32_t kind) const{
    const auto r=building_radius(kind);
    if(water_at(p))return false;
    if(distance(p,Pose{}.p)<r+.5)return false;
    for(const auto& s:scenery_)if(distance(p,s.p)<s.radius_m+r+.1)return false;
    for(const auto& node:resources_)if(distance(p,node.p)<resource_radius(node.kind)+r+.1)return false;
    for(const auto& bush:bushes_)if(distance(p,bush.p)<.55+r)return false;
    for(const auto& b:buildings_)if(distance(p,b.p)<building_radius(b.kind)+r+.1)return false;
    return true;
}
void WorldSystem::place_building(uint32_t kind){
    if(!assets_.player_item_count(building_item(kind))){say(NAUTILUS_NEED_MATERIALS);return;}
    if(buildings_.size()>=max_buildings||next_building_id_>max_building_id){say(NAUTILUS_BUILDING_LIMIT);return;}
    auto pose=actors_[0].pose;
    advance(pose,2.5/config_.radius);
    if(distance(actors_[0].pose.p,pose.p)<building_radius(kind)+config_.player_radius_m||!can_place(pose.p,kind)){say(NAUTILUS_PLACE_BLOCKED);return;}
    // 先预留建筑存储；扣除成品后只执行不分配的值写入。
    buildings_.reserve(buildings_.size()+1);
    if(assets_.take_item(building_item(kind))){
        buildings_.push_back({pose.p,pose.f,next_building_id_++,kind,0});invalidate_obstacles();
        say(NAUTILUS_PLACED);
    }
}
void WorldSystem::remove_building(){
    auto best=buildings_.end();double nearest=config_.reach;
    for(auto i=buildings_.begin();i!=buildings_.end();++i){
        const auto d=distance(actors_[0].pose.p,i->p);
        if(d<=nearest){nearest=d;best=i;}
    }
    if(best==buildings_.end()){say(NAUTILUS_NO_BUILDING);return;}
    if(assets_.add_player(building_item(best->kind),1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    buildings_.erase(best);invalidate_obstacles();say(NAUTILUS_REMOVED);
}
nautilus_home_state WorldSystem::home_state(uint64_t player_id,uint64_t planet_id,double day_fraction) const{
    nautilus_home_state out{player_id,planet_id,day_fraction,assets_.player_item_count("nautilus_wood"),assets_.player_item_count("nautilus_stone"),
        assets_.player_item_count("nautilus_bench"),assets_.player_item_count("nautilus_cabin"),static_cast<uint32_t>(buildings_.size()),
        config_.bench_wood,config_.cabin_wood,config_.cabin_stone};
    return out;
}
bool WorldSystem::restore_buildings(const PlanetProgress& world){
    if(world.buildings.size()>max_buildings||!world.next_building_id||world.next_building_id>max_building_id+1)return false;
    for(const auto& b:world.buildings){
        if(b.reserved||!valid_kind(b.kind)||!b.id||b.id>=world.next_building_id||!valid_pose({b.p,b.f})||
            !can_place(b.p,b.kind)||distance(actors_[0].pose.p,b.p)<building_radius(b.kind)||
            std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& old){return old.id==b.id;}))return false;
        buildings_.push_back(b);
    }
    next_building_id_=world.next_building_id;invalidate_obstacles();return true;
}
void WorldSystem::capture(PlanetProgress& out)const{
    out.friendship=friendship_;out.next_building_id=next_building_id_;
    for(size_t i=0;i<resources_.size();++i)out.resource_ready[i]=resources_[i].ready;
    out.bushes=bushes_;out.buildings=buildings_;
}
bool WorldSystem::validate_progress(const PlanetProgress& world)const{
    if(resources_.size()!=NAUTILUS_GENERATED_RESOURCES||world.friendship>max_friendship||world.bushes.empty()||world.bushes.size()>max_bushes||
       world.buildings.size()>max_buildings)return false;
    for(const auto& b:world.bushes)
        if(!valid_unit(b.p)||water_at(b.p)||!std::isfinite(b.ready)||b.ready<0||b.ready>config_.regrow)return false;
    for(auto ready:world.resource_ready)if(!std::isfinite(ready)||ready<0||ready>config_.resource_regrow_s)return false;
    return true;
}
bool WorldSystem::restore_progress(const PlanetProgress& world,uint32_t collection_mask){
    if(!validate_progress(world)||collection_mask>127)return false;
    // 仅在新建候选会话上恢复；失败时上层丢弃候选，不污染活动星球。
    friendship_=world.friendship;bushes_=world.bushes;
    if(!restore_buildings(world))return false;
    for(size_t i=0;i<resources_.size();++i)resources_[i].ready=world.resource_ready[i];
    collection_mask_=collection_mask;rebuild_spatial();refresh_obstacles();return true;
}
}
