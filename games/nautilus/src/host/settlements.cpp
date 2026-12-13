#include "nautilus/game_host.hpp"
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
    if(!scene||!housing||housing->planet!=scene->planet_id())return false;
    return population_.move_in(resident,home,construction_,scene->movement_config().industry.construction);
}
bool WorldServices::employ(const InstanceBinding& who,uint64_t period,const std::vector<Job>& jobs,
                           uint64_t supplied,bool habitable){
    const auto* scene=managed_surface(who);
    return scene&&population_.advance_settlement(scene->planet_id(),period,jobs,supplied,habitable,
        construction_,scene->movement_config().industry.construction);
}
std::optional<WorldServices::Workforce> WorldServices::settlement(uint64_t planet)const{
    return population_.view(planet);
}
bool WorldServices::connect(const InstanceBinding& who,uint64_t revision,std::vector<Link> links){
    const auto* scene=managed_surface(who);
    return scene&&supply_networks_.configure(scene->planet_id(),revision,std::move(links),construction_);
}
bool WorldServices::distribute(const InstanceBinding& who,uint64_t period,const std::vector<Offer>& offers,
                               const std::vector<Demand>& demands){
    const auto* scene=managed_surface(who);
    if(!scene)return false;
    const auto planet=scene->planet_id();
    const auto plan=supply_networks_.plan_supply(planet,supply_networks_.revision(planet),period,offers,demands,
                                                 construction_,terraforming_);
    return plan&&supply_networks_.commit(*plan,construction_,terraforming_);
}
std::optional<WorldServices::Supply> WorldServices::supply(uint64_t facility)const{
    return supply_networks_.view(facility);
}
std::optional<WorldServices::Shipment> WorldServices::dispatch(const InstanceBinding& who,uint64_t destination,
                                                               uint64_t period,int64_t load){
    const auto* scene=managed_surface(who);
    const auto target=building(destination);
    if(!scene||!target||target->planet!=scene->planet_id())return {};
    return supply_networks_.dispatch(destination,period,load,host_.tick_);
}
std::optional<WorldServices::Shipment> WorldServices::arrive(uint64_t id){
    // 中断的货运先按当前网络重算，重新出发后不能沿原到达时间签收。
    const auto item=supply_networks_.shipment(id);
    if(item&&item->path.empty()){
        supply_networks_.reroute(id,host_.tick_);
        return {};
    }
    return supply_networks_.arrive(id,host_.tick_);
}

}
