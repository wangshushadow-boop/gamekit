#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
const SurfaceScene* WorldServices::managed_surface(const InstanceBinding& who)const{
    if(!host_.writable_character(who)||host_.directory_.kind(who.address.instance_id)!=SceneKind::surface)return nullptr;
    const auto& scene=host_.surface_scene(who.address.instance_id);
    return host_.directory_.owner(scene.planet_id())==who.player_id?&scene:nullptr;
}
bool WorldServices::move_in(const InstanceBinding& who,uint64_t resident,uint64_t home){
    const auto* scene=managed_surface(who);
    const auto housing=building(home);
    if(!scene||!housing||housing->planet!=scene->planet_id()||housing->owner!=who.player_id||
       !population_.move_in(resident,home,construction_,scene->movement_config().industry.construction))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::start_shift(const InstanceBinding& who,uint64_t period,const std::vector<Job>& jobs){
    const auto* scene=managed_surface(who);
    if(!scene||jobs.size()>UINT32_MAX)return false;
    const auto planet=scene->planet_id();
    const auto town=settlement(planet);
    if(!town)return false;
    auto reachable=[&](uint64_t id){
        const auto site=building(id);
        return site&&site->planet==planet&&site->owner==who.player_id&&passable(planet,site->region_id,site->entrance);
    };
    for(const auto& job:jobs){
        const auto home=town->homes.find(job.resident);
        if(home==town->homes.end()||!reachable(home->second)||!reachable(job.facility))return false;
    }
    const auto& config=scene->movement_config();
    auto next=population_;
    if(!next.advance_settlement(planet,period,jobs,jobs.size(),true,construction_,config.industry.construction))return false;
    // 每名上岗居民消耗一份口粮。先核验整班岗位，拒绝重复班次时不扣物资。
    if(!jobs.empty()){
        const business::simulation::items::Material food{config.items.inventory.roles.berry,static_cast<uint32_t>(jobs.size())};
        if(!host_.writable_character(who)->consume(who.character_id,{&food,1},[]{return true;}))return false;
    }
    population_=std::move(next);
    // 排班和供电先后顺序不限。两次提交均封闭此前的等待区间，不把停工算作工时。
    for(const auto& job:jobs)if(production_.occupied(job.facility))
        production_.idle_until(job.facility,host_.tick_*simulation_step_ms);
    ++checkpoint_revision_;
    deploy(who.address);
    return true;
}
std::optional<WorldServices::Workforce> WorldServices::settlement(uint64_t planet)const{
    return population_.view(planet);
}
bool WorldServices::connect(const InstanceBinding& who,uint64_t revision,std::vector<Link> links){
    const auto* scene=managed_surface(who);
    if(!scene||!supply_networks_.configure(scene->planet_id(),revision,std::move(links),construction_))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::power_grid(const InstanceBinding& who,uint64_t period,uint64_t generator,
                               const std::vector<Demand>& demands){
    const auto* scene=managed_surface(who);
    const auto plant=building(generator);
    if(!scene||!plant||plant->planet!=scene->planet_id()||plant->owner!=who.player_id)return false;
    const auto& config=scene->movement_config();
    const auto* def=config.industry.construction.building(plant->kind);
    if(!def||def->power_output<=0||demands.empty())return false;
    auto next=supply_networks_;
    const auto plan=next.plan_supply(plant->planet,next.revision(plant->planet),period,
        {{generator,def->power_output,0}},demands,construction_,terraforming_);
    if(!plan||!next.commit(*plan,construction_,terraforming_))return false;
    // 一份燃料运行一轮，供电量只读建筑目录，不能由请求方指定。
    const business::simulation::items::Material fuel{config.items.inventory.roles.wood,1};
    if(!host_.writable_character(who)->consume(who.character_id,{&fuel,1},[]{return true;}))return false;
    supply_networks_=std::move(next);
    for(const auto& demand:demands)if(production_.occupied(demand.facility))
        production_.idle_until(demand.facility,host_.tick_*simulation_step_ms);
    ++checkpoint_revision_;
    return true;
}
std::optional<WorldServices::Supply> WorldServices::supply(uint64_t facility)const{
    return supply_networks_.view(facility);
}
std::optional<WorldServices::Shipment> WorldServices::dispatch(const InstanceBinding& who,uint64_t destination,
                                                               uint64_t period,int64_t load){
    const auto* scene=managed_surface(who);
    const auto target=building(destination);
    if(!scene||!target||target->planet!=scene->planet_id())return {};
    const auto result=supply_networks_.dispatch(destination,period,load,host_.tick_);
    if(result)++checkpoint_revision_;
    return result;
}
std::optional<WorldServices::Shipment> WorldServices::arrive(uint64_t id){
    if(commerce_.in_transit(id))return {};
    // 中断的货运先按当前网络重算，重新出发后不能沿原到达时间签收。
    const auto item=supply_networks_.shipment(id);
    if(item&&item->path.empty()){
        if(supply_networks_.reroute(id,host_.tick_))++checkpoint_revision_;
        return {};
    }
    const auto arrived=supply_networks_.arrive(id,host_.tick_);
    if(arrived)++checkpoint_revision_;
    return arrived;
}

}
