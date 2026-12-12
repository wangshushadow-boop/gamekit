#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/actor/world_query.hpp"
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
    for(auto i:spatial_system_.actors_near(player.pose.p,config_.reach,actors_.size())){
        const auto& rabbit=actors_[i];
        if(rabbit.home_rabbit&&rabbit.mode!=NAUTILUS_REST&&
           distance(player.pose.p,rabbit.pose.p)<config_.reach&&assets_.owned_count(player.id,"nautilus_berry")){
            if(assets_.take_item(player.id,"nautilus_berry")){
                friendship_=std::min(friendship_+1,max_friendship);say(NAUTILUS_FED);
            }
            return;
        }
    }
    auto it=bushes_.end();
    for(auto i:spatial_system_.bushes_near(player.pose.p,config_.reach,bushes_.size()))if(bushes_[i].ready==0&&distance(player.pose.p,bushes_[i].p)<config_.reach){it=bushes_.begin()+i;break;}
    if(it==bushes_.end()){say(NAUTILUS_NO_FRUIT);return;}
    active_bushes_.reserve(active_bushes_.size()+1);
    if(assets_.give(player.id,"nautilus_berry")!=E::none){say(NAUTILUS_BAG_FULL);return;}
    it->ready=config_.regrow;active_bushes_.push_back(size_t(it-bushes_.begin()));
    if(auto* actor=actors_.find(player.id))actor->collection_mask()|=NAUTILUS_FOUND_BERRY;
    say(NAUTILUS_COLLECTED);
}
void WorldSystem::plant(const ActorRuntime& player){
    if(!player.acting_player_id()){say(NAUTILUS_OWNERSHIP_REQUIRED);return;}
    if(!assets_.owned_count(player.id,"nautilus_berry")&&!assets_.owned_count(player.id,"nautilus_seed")){say(NAUTILUS_NEED_BERRY);return;}
    const auto p=player.pose.p;
    if(water_at(p)){say(NAUTILUS_TOO_CLOSE);return;}
    const auto range=std::max(1.3,spatial_system_.obstacle_extent()+.55);
    for(const auto& hit:spatial_system_.cells().range_candidates(p,range,layer(Layer::building)|layer(Layer::bush))){
        const double gap=hit.layer==Layer::bush?1.3:building_radius(buildings().at(hit.payload).kind)+.55;
        if(distance(p,hit.position)<gap){say(NAUTILUS_TOO_CLOSE);return;}
    }
    if(bushes_.size()>=max_bushes){say(NAUTILUS_GARDEN_FULL);return;}
    // 先预留内存再消耗物品，失败不会丢失浆果。
    bushes_.reserve(bushes_.size()+1);active_bushes_.reserve(active_bushes_.size()+1);
    SceneEntities::Reservation bush(entities_,EntityKind::bush);
    spatial_system_.cells().put(bush.id(),p,Layer::bush,bushes_.size());
    bool paid=false;
    try{paid=assets_.take_item(player.id,"nautilus_seed")||assets_.take_item(player.id,"nautilus_berry");}
    catch(...){spatial_system_.cells().erase(bush.id());throw;}
    if(!paid){spatial_system_.cells().erase(bush.id());return;}
    bushes_.push_back({p,config_.regrow,bush.id()});bush.commit();
    active_bushes_.push_back(bushes_.size()-1);
    say(NAUTILUS_PLANTED);
}
void WorldSystem::initialize(){
    if(!resources_.empty()||!bushes_.empty()||!scenery_.empty())throw std::logic_error("world already initialized");
    bushes_.push_back({place(1.9,-1.7,config_.radius).p,0,entities_.initial_bush()});
    rock_=place(4,-9,config_.radius).p;home_=place(0,-4,config_.radius).p;
    init_resources();init_scenery();
    for(size_t i=0;i<resources_.size();++i)resources_[i].id=entities_.resource(i);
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
// 落刀时重新按实体编号解析并验证，目标消失或冷却时不能采到其他资源。
void WorldSystem::collect_resource(const ActorRuntime& player,EntityId id,bool directional){
    const auto slot=spatial_system_.cells().payload(id,Layer::resource);
    if(!slot){say(NAUTILUS_RESOURCE_MISSING);return;}
    const auto index=*slot;
    auto& resource=resources_.at(index);
    if(resource.id!=id)throw std::logic_error("资源编号与空间索引不一致");
    if((directional&&surface_height(player)>config_.charge_height)||
       !gatherable(player,resource.p,resource.ready==0,config_,directional,surface_spatial_rules(config_.radius))){
        say(NAUTILUS_RESOURCE_MISSING);return;
    }
    active_resources_.reserve(active_resources_.size()+1);
    if(assets_.give(player.id,resource.kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone")!=E::none){say(NAUTILUS_BAG_FULL);return;}
    resource.ready=config_.resource_regrow_s;
    active_resources_.push_back(index);
    if(auto* actor=actors_.find(player.id))actor->collection_mask()|=resource.kind==NAUTILUS_WOOD?NAUTILUS_FOUND_WOOD:NAUTILUS_FOUND_STONE;
    say(NAUTILUS_GATHERED);
}
bool WorldSystem::clear_building_site(Vec3 p,double radius)const{
    if (water_at(p) || distance(p, Pose{}.p) < radius + .5) return false;
    const auto mask=layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::bush);
    const auto range=radius+std::max(.55,spatial_system_.obstacle_extent()+.1);
    for(const auto& hit:spatial_system_.cells().range_candidates(p,range,mask)){
        double gap=.55;
        if(hit.layer==Layer::scenery)gap=scenery_.at(hit.payload).radius_m+.1;
        if(hit.layer==Layer::resource)gap=resource_radius(resources_.at(hit.payload).kind)+.1;
        if(distance(p,hit.position)<radius+gap)return false;
    }
    return true;
}
uint32_t WorldSystem::craft(const ActorRuntime& player,uint32_t kind){
    const uint32_t result = construction_.craft(player, kind,near_shop(player));
    say(result);
    return result;
}
bool WorldSystem::preview_building(const ActorRuntime& player,uint32_t kind,double rotation_rad,nautilus_building& out) const{
    return construction_.preview(player, kind, rotation_rad, out);
}
uint32_t WorldSystem::place_building(const ActorRuntime& player,uint32_t kind,double rotation_rad,uint32_t scope){
    const uint32_t result = construction_.place(player, kind, rotation_rad,scope);
    say(result);
    return result;
}
uint32_t WorldSystem::remove_building(const ActorRuntime& player,uint64_t id){
    const uint32_t result = construction_.remove(player, id);
    say(result);
    return result;
}
nautilus_home_state WorldSystem::home_state(const ActorRuntime& player,uint64_t planet_id,double day_fraction) const{
    const auto& bench=*config_.home.building(NAUTILUS_BENCH);
    const auto& cabin=*config_.home.building(NAUTILUS_CABIN);
    nautilus_home_state out{player.controller().player_id,planet_id,day_fraction,assets_.owned_count(player.id,"nautilus_wood"),assets_.owned_count(player.id,"nautilus_stone"),
        assets_.owned_count(player.id,bench.kit_item()),assets_.owned_count(player.id,cabin.kit_item()),static_cast<uint32_t>(buildings().size()),
        bench.material_cost("nautilus_wood"),cabin.material_cost("nautilus_wood"),cabin.material_cost("nautilus_stone")};
    return out;
}
void WorldSystem::capture(PlanetProgress& out)const{
    out.friendship=friendship_;
    construction_.capture(out);
    capture_facilities(out);
    out.spawns.clear();
    for(const auto& actor:actors_)if(!actor.character)out.spawns.push_back({actor.id,generated_kind(actor.kind)});
    for(size_t i=0;i<resources_.size();++i){
        out.resource_ids[i]=resources_[i].id;
        out.resource_ready[i]=resources_[i].ready;
    }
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
bool WorldSystem::restore_progress(const PlanetProgress& world){
    if(!validate_progress(world))return false;
    // 仅在新建候选会话上恢复；失败时上层丢弃候选，不污染活动星球。
    friendship_=world.friendship;bushes_=world.bushes;
    for(size_t i=0;i<resources_.size();++i){
        resources_[i].id=world.resource_ids[i];
        resources_[i].ready=world.resource_ready[i];
    }
    // 先恢复地物，再逐个校验建筑与已入格对象的间距。
    rebuild_spatial();refresh_obstacles();
    if(!construction_.restore(world)||!restore_facilities(world))return false;
    spatial_system_.invalidate_obstacles();
    refresh_obstacles();return true;
}
}
