#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
namespace terrain=business::industry::terraforming;
namespace {
constexpr uint32_t width=NAUTILUS_TERRAIN_WIDTH;
uint32_t offset(uint32_t anchor,uint32_t cell){
    return anchor-1+(cell/terrain::columns)*width+cell%terrain::columns;
}
bool initialize(terrain::Service& store,const SurfaceScene& scene,uint32_t id){
    if(!terrain::valid_anchor(id))return false;
    if(store.view(scene.planet_id(),id))return true;
    std::vector<int32_t> heights;
    std::vector<double> water;
    for(uint32_t i=0;i<terrain::rows*terrain::columns;++i){
        const auto& sample=scene.terrain()[offset(id,i)];
        heights.push_back(static_cast<int32_t>(std::lround(sample.height_m*100)));
        const bool wet=sample.surface==NAUTILUS_WATER||sample.surface==NAUTILUS_RIVER;
        water.push_back(wet?std::max(0.,-heights.back()/100.):0.);
    }
    return store.create(scene.planet_id(),id,std::move(heights),std::move(water));
}
void project(std::vector<nautilus_terrain_sample>& samples,const terrain::TerrainView& region,double radius){
    for(uint32_t cell=0;cell<region.heights_cm.size();++cell){
        auto index=offset(region.region_id,cell);
        auto& sample=samples.at(index);
        const auto height=region.heights_cm[cell]/100.;
        if(height<=-radius)throw std::invalid_argument("地表高度超出星球半径");
        if(region.volumes_m3[cell]>0)sample.surface=NAUTILUS_WATER;
        else if(sample.surface==NAUTILUS_WATER||sample.surface==NAUTILUS_RIVER)sample.surface=NAUTILUS_LAND;
        sample.height_m=static_cast<float>(height);
        if(index%width==0)samples[index+width-1]=sample;
    }
}
}
SurfaceScene::Ground SurfaceScene::prepare_ground(std::vector<nautilus_terrain_sample> samples){
    Ground result{std::move(samples),{}};
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physics_actor_capacity_)result.motion=ground_motion(result.samples,physics_actor_capacity_);
#endif
    return result;
}
void SurfaceScene::publish_ground(Ground&& ground)noexcept{
    planet_.samples_=std::move(ground.samples);
    if(ground.motion)movement_system_.set_player_motion(std::move(ground.motion));
    ++physics_scene_revision_;
}
void WorldServices::restore_ground(SurfaceScene& scene)const{
    const auto regions=terraforming_.regions(scene.planet_id());
    if(regions.empty())return;
    auto samples=scene.planet_.samples();
    for(const auto& region:regions)project(samples,region,scene.radius());
    scene.publish_ground(scene.prepare_ground(std::move(samples)));
}
std::optional<WorldServices::GroundView> WorldServices::ground(uint64_t planet,uint32_t region)const{
    return terraforming_.view(planet,region);
}
bool WorldServices::passable(uint64_t planet,uint32_t region,uint32_t cell)const{
    const auto land=ground(planet,region);
    return land&&construction_.passable(*land,cell);
}
std::optional<WorldServices::GroundPlan> WorldServices::preview(const InstanceBinding& who,uint32_t region,const Edits& edits)const{
    if(!host_.writable_character(who)||host_.runtime(who.address.instance_id).kind()!=SceneKind::surface)return {};
    const auto& scene=host_.surface_scene(who.address.instance_id);
    const auto permit=access(who.player_id,scene.planet_id(),Action::terraform);
    if(!permit.allowed)return {};
    auto draft=terraforming_;
    if(!initialize(draft,scene,region))return {};
    auto plan=draft.plan_terraform(scene.planet_id(),region,edits,draft.view(scene.planet_id(),region)->revision,permit);
    if(!plan||!construction_.valid_for(plan->after))return {};
    return plan;
}
std::optional<WorldServices::Building> WorldServices::building(uint64_t id)const{
    return construction_.view(id);
}
std::optional<WorldServices::BuildPlan> WorldServices::plan_build(const InstanceBinding& who,uint32_t region,
        uint32_t kind,const std::vector<uint32_t>& cells,uint32_t entrance)const{
    if(!host_.writable_character(who)||host_.directory_.kind(who.address.instance_id)!=SceneKind::surface)return {};
    const auto& scene=host_.surface_scene(who.address.instance_id);
    const auto permit=access(who.player_id,scene.planet_id(),Action::build);
    auto terrain=terraforming_;
    if(!permit.allowed||!initialize(terrain,scene,region))return {};
    const auto current=terrain.view(scene.planet_id(),region);
    return construction_.plan_build(scene.config_.industry.construction,*current,kind,cells,entrance,current->revision,permit);
}
bool WorldServices::build(const InstanceBinding& who,const BuildPlan& plan){
    auto* domain=host_.writable_character(who);
    if(!domain||host_.directory_.kind(who.address.instance_id)!=SceneKind::surface)return false;
    const auto& scene=host_.surface_scene(who.address.instance_id);
    const auto planet=scene.planet_id();
    const auto region=plan.building.region_id;
    auto terrain=terraforming_;
    auto next=construction_;
    if(!initialize(terrain,scene,region)||!next.commit(plan,scene.config_.industry.construction,
        *terrain.view(planet,region),access(who.player_id,planet,Action::build)))return false;
    std::vector<business::simulation::items::Material> cost;
    for(const auto& ingredient:plan.cost)cost.push_back({ingredient.item,ingredient.quantity});
    if(!domain->consume(who.character_id,cost,[]{return true;}))return false;
    construction_=std::move(next);
    terraforming_=std::move(terrain);
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::terraform(const InstanceBinding& who,const GroundPlan& plan){
    auto* domain=host_.writable_character(who);
    if(!domain||host_.runtime(who.address.instance_id).kind()!=SceneKind::surface)return false;
    auto& origin=host_.surface_scene(who.address.instance_id);
    const auto planet=origin.planet_id();
    if(planet!=plan.before.planet||plan.materials<0)return false;
    const auto permit=access(who.player_id,planet,Action::terraform);
    auto next=terraforming_;
    if(!initialize(next,origin,plan.before.region_id)||!next.commit(plan,permit)||
       !construction_.valid_for(plan.after))return false;
    // 一颗星球的分线共享地形。先完成全部可失败的碰撞构建，休眠分线在激活时重建。
    std::vector<std::pair<SurfaceScene*,SurfaceScene::Ground>> updates;
    for(const auto& [id,mount]:host_.directory_.mounts()){
        if(mount.planet_id!=planet||!host_.scenes_.active(id)||host_.directory_.kind(id)!=SceneKind::surface)continue;
        if(host_.instance_busy(id))return false;
        auto& scene=host_.surface_scene(id);
        auto samples=scene.planet_.samples();
        try{
            project(samples,plan.after,scene.radius());
            updates.emplace_back(&scene,scene.prepare_ground(std::move(samples)));
        }catch(const std::exception&){return false;}
    }
    if(plan.materials){
        const business::simulation::items::Material fill{origin.config_.items.inventory.roles.stone,
                                                        static_cast<uint32_t>(plan.materials)};
        if(!domain->consume(who.character_id,{&fill,1},[]{return true;}))return false;
    }
    terraforming_=std::move(next);
    for(auto& [scene,ground]:updates)scene->publish_ground(std::move(ground));
    ++checkpoint_revision_;
    return true;
}
}
