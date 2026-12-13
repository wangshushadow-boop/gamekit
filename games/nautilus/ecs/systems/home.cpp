#include "nautilus/surface/spatial_rules.hpp"
#include "gamekit/placement/placement.hpp"
#include "nautilus/ecs/world/world_query.hpp"
#include "nautilus/ecs/systems/world_system.hpp"
#include "gamekit/growth/growth.hpp"
#include "gamekit/interaction/interaction.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace nautilus {
namespace {
using E=gamekit::inventory::InventoryError;
constexpr size_t max_bushes=4096;
}
void WorldSystem::interact(const ActorRuntime& player){
    namespace interaction = gamekit::interaction;
    // 沿用空间顺序，先喂家兔，再摘首个成熟果丛。
    const interaction::Query query{.reach=config_.reach,.include_boundary=false};
    for(auto i:spatial_system_.actors_near(player.pose.p,config_.reach,actors_.size())){
        const auto& rabbit=actors_[i];
        if(rabbit.spawn.home_rabbit&&rabbit.behavior.mode!=NAUTILUS_REST&&
           query.check({rabbit.id,distance(player.pose.p,rabbit.pose.p)})==interaction::Error::none&&
           assets_.owned_count(player.id,"nautilus_berry")){
            if(assets_.take_item(player.id,"nautilus_berry")){
                friendship_.adjust(1);say(NAUTILUS_FED);
            }
            return;
        }
    }
    const gamekit::growth::Cycle cycle(config_.regrow);
    for(auto i:spatial_system_.bushes_near(player.pose.p,config_.reach,bushes_.size())){
        auto& bush=bushes_[i];
        const auto regrowth=cycle.after_harvest(bush.ready);
        if(!regrowth||query.check({bush.id,distance(player.pose.p,bush.p)})!=interaction::Error::none)continue;
        active_bushes_.reserve(active_bushes_.size()+1);
        if(assets_.give(player.id,"nautilus_berry")!=E::none){say(NAUTILUS_BAG_FULL);return;}
        bush.ready=*regrowth;active_bushes_.push_back(i);
        if(auto* actor=actors_.find(player.id))actor->collection().discover(NAUTILUS_FOUND_BERRY);
        say(NAUTILUS_COLLECTED);return;
    }
    say(NAUTILUS_NO_FRUIT);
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
// 冷却队列属于世界资源，而不是空间索引。
void WorldSystem::rebuild_spatial(){
    spatial_system_.rebuild(actors_,bushes_,resources_);
    active_bushes_.clear();active_resources_.clear();
    for(size_t i=0;i<bushes_.size();++i)if(bushes_[i].ready>0)active_bushes_.push_back(i);
    for(size_t i=0;i<resources_.size();++i)if(resources_[i].ready>0)active_resources_.push_back(i);
}
void WorldSystem::advance_cooldowns(double dt,double growth){
    // 两条调度路径采用相同的 20ms 步长，天气倍率只影响果丛。
    const auto update=[&](auto& rows,auto& active,gamekit::growth::Interval interval){
        if(scheduler_.config().active_cooldowns){
            for(auto i:active)rows[i].ready=gamekit::growth::advance(rows[i].ready,interval);
        }else{
            for(auto& row:rows)row.ready=gamekit::growth::advance(row.ready,interval);
        }
        std::erase_if(active,[&](size_t i){return rows[i].ready==0;});
    };
    update(bushes_,active_bushes_,{dt,growth});
    update(resources_,active_resources_,{dt});
}
// 落刀时重新按实体编号解析并验证，目标消失或冷却时不能采到其他资源。
void WorldSystem::collect_resource(const ActorRuntime& player,EntityId id,bool directional){
    const auto slot=spatial_system_.cells().payload(id,Layer::resource);
    if(!slot){say(NAUTILUS_RESOURCE_MISSING);return;}
    const auto index=*slot;
    auto& resource=resources_.at(index);
    if(resource.id!=id)throw std::logic_error("资源编号与空间索引不一致");
    const auto regrowth=gamekit::growth::Cycle(config_.resource_regrow_s).after_harvest(resource.ready);
    if((directional&&surface_height(player)>config_.charge_height)||
       !gatherable(player,resource.p,regrowth.has_value(),config_,directional,surface_spatial_rules(config_.radius))){
        say(NAUTILUS_RESOURCE_MISSING);return;
    }
    active_resources_.reserve(active_resources_.size()+1);
    if(assets_.give(player.id,resource.kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone")!=E::none){say(NAUTILUS_BAG_FULL);return;}
    resource.ready=*regrowth;
    active_resources_.push_back(index);
    if(auto* actor=actors_.find(player.id))
        actor->collection().discover(resource.kind==NAUTILUS_WOOD?NAUTILUS_FOUND_WOOD:NAUTILUS_FOUND_STONE);
    say(NAUTILUS_GATHERED);
}
bool WorldSystem::clear_building_site(Vec3 p,double radius)const{
    namespace placement = gamekit::placement;
    if (water_at(p) || placement::check_circles({radius}, {.5}, distance(p, Pose{}.p)) != placement::Error::none)
        return false;
    const auto mask=layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::bush);
    const auto range=radius+std::max(.55,spatial_system_.obstacle_extent()+.1);
    for(const auto& hit:spatial_system_.cells().range_candidates(p,range,mask)){
        double gap=.55;
        if(hit.layer==Layer::scenery)gap=scenery_.at(hit.payload).radius_m+.1;
        if(hit.layer==Layer::resource)gap=resource_radius(resources_.at(hit.payload).kind)+.1;
        if (placement::check_circles({radius}, {gap}, distance(p, hit.position)) != placement::Error::none)
            return false;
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
    const auto& bench=*config_.industry.construction.building(NAUTILUS_BENCH);
    const auto& cabin=*config_.industry.construction.building(NAUTILUS_CABIN);
    nautilus_home_state out{player.controller().player_id,planet_id,day_fraction,assets_.owned_count(player.id,"nautilus_wood"),assets_.owned_count(player.id,"nautilus_stone"),
        assets_.owned_count(player.id,bench.kit_item()),assets_.owned_count(player.id,cabin.kit_item()),static_cast<uint32_t>(buildings().size()),
        bench.material_cost("nautilus_wood"),cabin.material_cost("nautilus_wood"),cabin.material_cost("nautilus_stone")};
    return out;
}
void WorldSystem::capture(PlanetProgress& out)const{
    out.friendship=friendship();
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
    if(resources_.size()!=NAUTILUS_GENERATED_RESOURCES||world.friendship>static_cast<uint64_t>(friendship_rules.maximum)||
       world.bushes.empty()||world.bushes.size()>max_bushes||
       world.buildings.size()>ConstructionSystem::max_buildings)return false;
    const gamekit::growth::Cycle bush_cycle(config_.regrow),resource_cycle(config_.resource_regrow_s);
    for(const auto& b:world.bushes)
        if(!valid_unit(b.p)||water_at(b.p)||!bush_cycle.valid(b.ready))return false;
    for(auto ready:world.resource_ready)if(!resource_cycle.valid(ready))return false;
    return true;
}
bool WorldSystem::restore_progress(const PlanetProgress& world){
    if(!validate_progress(world))return false;
    // 仅在新建候选会话上恢复；失败时上层丢弃候选，不污染活动星球。
    if(!friendship_.restore({friendship_rules,static_cast<int64_t>(world.friendship)}))return false;
    bushes_=world.bushes;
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
