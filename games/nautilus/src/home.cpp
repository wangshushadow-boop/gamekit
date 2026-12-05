#include "nautilus/systems/world_system.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace nautilus {
namespace {
using E=gamekit::inventory::InventoryError;
constexpr size_t max_bushes=4096;
constexpr uint64_t max_friendship=9007199254740991ULL; // 客户端可精确表示的整数上限
}
void WorldSystem::interact(const ActorRuntime& player){
    const auto& rabbit=actors_[1];
    if(player.id==actors_.player().id&&rabbit.mode!=NAUTILUS_REST&&distance(player.pose.p,rabbit.pose.p)<config_.reach&&assets_.berries()){
        if(assets_.take_berry()){friendship_=std::min(friendship_+1,max_friendship);say(NAUTILUS_FED);}return;
    }
    auto it=bushes_.end();
    for(auto i:spatial_system_.bushes_near(player.pose.p,config_.reach,bushes_.size()))if(bushes_[i].ready==0&&distance(player.pose.p,bushes_[i].p)<config_.reach){it=bushes_.begin()+i;break;}
    if(it==bushes_.end()){say(NAUTILUS_NO_FRUIT);return;}
    active_bushes_.reserve(active_bushes_.size()+1);
    if(assets_.give(player.id,"nautilus_berry")!=E::none){say(NAUTILUS_BAG_FULL);return;}
    it->ready=config_.regrow;active_bushes_.push_back(size_t(it-bushes_.begin()));if(player.id==actors_.player().id)collection_mask_|=NAUTILUS_FOUND_BERRY;say(NAUTILUS_COLLECTED);
}
void WorldSystem::plant(const ActorRuntime& player){
    if(!may_manage(player)){say(NAUTILUS_OWNERSHIP_REQUIRED);return;}
    if(!assets_.berries()&&!assets_.player_item_count("nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=player.pose.p;
    const bool near_building=std::any_of(buildings().begin(),buildings().end(),[&](const auto& b){return distance(p,b.p)<building_radius(b.kind)+.55;});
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
    bushes_.push_back({place(1.9,-1.7,config_.radius).p,0});
    rock_=place(4,-9,config_.radius).p;home_=place(0,-4,config_.radius).p;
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
// 出手和落刀共用前方 90° 的采集范围。
bool WorldSystem::can_gather_resource(const ActorRuntime& player,const nautilus_resource& resource) const{
    if(resource.ready>0||player.height_>config_.charge_height)return false;
    const auto& pose=player.pose;
    const double d=distance(pose.p,resource.p);
    return d<=config_.reach&&(d<.001||dot(pose.f,toward(pose.p,resource.p))>=0.7071067811865476);
}
void WorldSystem::collect_resource(const ActorRuntime& player,size_t index){
    if(!player.session||index>=resources_.size()||resources_[index].ready!=0||
       distance(player.pose.p,resources_[index].p)>config_.reach)return;
    auto& resource=resources_[index];
    active_resources_.reserve(active_resources_.size()+1);
    if(assets_.give(player.id,resource.kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone")!=E::none){say(NAUTILUS_BAG_FULL);return;}
    resource.ready=config_.resource_regrow_s;
    active_resources_.push_back(index);
    if(player.id==actors_.player().id)collection_mask_|=resource.kind==NAUTILUS_WOOD?NAUTILUS_FOUND_WOOD:NAUTILUS_FOUND_STONE;
    say(NAUTILUS_GATHERED);
}
uint32_t WorldSystem::craft(const ActorRuntime& player,uint32_t kind){
    const uint32_t result = may_manage(player) ? construction_.craft(*this, kind) : uint32_t(NAUTILUS_OWNERSHIP_REQUIRED);
    say(result);
    return result;
}
bool WorldSystem::preview_building(uint32_t kind,double rotation_rad,nautilus_building& out) const{
    return construction_.preview(*this, kind, rotation_rad, out) && may_manage(actors_.player());
}
uint32_t WorldSystem::place_building(const ActorRuntime& player,uint32_t kind,double rotation_rad){
    const uint32_t result = may_manage(player) ? construction_.place(*this, kind, rotation_rad) : uint32_t(NAUTILUS_OWNERSHIP_REQUIRED);
    say(result);
    return result;
}
uint32_t WorldSystem::remove_building(const ActorRuntime& player,uint64_t id){
    const uint32_t result = may_manage(player) ? construction_.remove(*this, id) : uint32_t(NAUTILUS_OWNERSHIP_REQUIRED);
    say(result);
    return result;
}
nautilus_home_state WorldSystem::home_state(uint64_t player_id,uint64_t planet_id,double day_fraction) const{
    const auto& bench=*config_.home.building(NAUTILUS_BENCH);
    const auto& cabin=*config_.home.building(NAUTILUS_CABIN);
    nautilus_home_state out{player_id,planet_id,day_fraction,assets_.player_item_count("nautilus_wood"),assets_.player_item_count("nautilus_stone"),
        assets_.player_item_count(bench.kit_item),assets_.player_item_count(cabin.kit_item),static_cast<uint32_t>(buildings().size()),
        bench.wood,cabin.wood,cabin.stone};
    return out;
}
void WorldSystem::capture(PlanetProgress& out)const{
    out.friendship=friendship_;
    construction_.capture(out);
    capture_facilities(out);
    for(size_t i=0;i<resources_.size();++i)out.resource_ready[i]=resources_[i].ready;
    out.bushes=bushes_;
}
bool WorldSystem::validate_progress(const PlanetProgress& world)const{
    if(resources_.size()!=NAUTILUS_GENERATED_RESOURCES||world.friendship>max_friendship||world.bushes.empty()||world.bushes.size()>max_bushes||
       world.buildings.size()>ConstructionSystem::max_buildings)return false;
    for(const auto& b:world.bushes)
        if(!valid_unit(b.p)||water_at(b.p)||!std::isfinite(b.ready)||b.ready<0||b.ready>config_.regrow)return false;
    for(auto ready:world.resource_ready)if(!std::isfinite(ready)||ready<0||ready>config_.resource_regrow_s)return false;
    return true;
}
bool WorldSystem::restore_progress(const PlanetProgress& world,uint32_t collection_mask){
    if(!validate_progress(world)||collection_mask>127)return false;
    // 仅在新建候选会话上恢复；失败时上层丢弃候选，不污染活动星球。
    friendship_=world.friendship;bushes_=world.bushes;
    if(!construction_.restore(*this,world)||!restore_facilities(world))return false;
    for(size_t i=0;i<resources_.size();++i)resources_[i].ready=world.resource_ready[i];
    collection_mask_=collection_mask;rebuild_spatial();refresh_obstacles();return true;
}
}
