#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
bool WorldServices::valid_engine(const EngineeringRequest& request)const{
    const auto engine=building(request.engine);
    return engine&&engine->planet==request.planet&&engine->owner==request.owner&&
        host_.directory_.owner(request.planet)==request.owner;
}

std::optional<std::vector<WorldServices::Relocation>> WorldServices::relocations(const EngineeringRequest& r)const{
    std::vector<Relocation> out;
    if(!valid_engine(r)||law_enforcement_.under_attack(r.planet))return {};
    if(!r.target)return out;
    // 只接收能够完整安置的目标。未挂载的持久地形和历史业务引用仍算资产。
    if(has_planet_assets(r.target)||property_.has_delegations(r.target)||
       offline_.has_delegations(r.target,host_.tick_*simulation_step_ms))return {};
    // 程序生成的私人星球预留一个地表。只有从未生成内容且没有外部引用的空位可收回。
    const auto& directory=host_.directory_;
    for(const auto& [id,mount]:directory.mounts()){
        if(mount.planet_id!=r.target)continue;
        const InstanceAddress at{mount.universe_id,id};
        const auto& slot=directory.instances().at(id);
        const auto* surface=std::get_if<SurfaceInstanceData>(&slot.data);
        if(!surface||surface->progress||surface->generation!=PlanetGeneration{}||host_.scenes_.active(id)||
           slot.activity!=InstanceActivity::on_demand||directory.spawn(at.universe_id)==id||
           space_travel_.references(at)||vehicles_.at(at))return {};
        for(const auto& [character,location]:host_.locations_)if(location.address==at)return {};
        for(const auto& [tx,receipt]:host_.asset_transactions_)if(receipt.address==at)return {};
        for(const auto& [drop,value]:host_.drops_){
            const auto record=host_.entity(drop);
            if(!record||record->instance_id==id)return {};
        }
        out.push_back({Relocation::Kind::instance,id,r.target,r.planet,directory.revision()});
    }
    if(host_.directory_.home(r.owner)==r.target)
        out.push_back({Relocation::Kind::home,r.owner,r.target,r.planet,host_.directory_.revision()});
    return out;
}
std::vector<WorldServices::Encounter> WorldServices::encounters(const EngineeringRequest& request)const{
    return planetary_engineering_.encounters(host_.directory_,request);
}
std::optional<WorldServices::EngineeringProject> WorldServices::start_engineering(
    const InstanceBinding& who,EngineeringRequest request){
    const auto* scene=managed_surface(who);
    const auto engine=building(request.engine);
    if(!scene||scene->planet_id()!=request.planet||who.player_id!=request.owner||!engine)return {};
    const auto* def=scene->movement_config().industry.construction.building(engine->kind);
    if(!def||!def->planetary_engine)return {};
    if(!request.target&&!host_.rules_.can_place_planet(host_.directory_,request.planet,request.destination))return {};
    const auto assets=relocations(request);
    if(!assets)return {};
    return planetary_engineering_.start(host_.directory_,property_,request,host_.tick_,*assets);
}
std::optional<WorldServices::EngineeringProject> WorldServices::engineering(uint64_t id)const{
    return planetary_engineering_.view(id);
}
bool WorldServices::pause_engineering(const InstanceBinding& who,uint64_t id,bool paused){
    return host_.writable_character(who)&&planetary_engineering_.pause(id,who.player_id,paused);
}
bool WorldServices::cancel_engineering(const InstanceBinding& who,uint64_t id){
    return host_.writable_character(who)&&planetary_engineering_.cancel(id,who.player_id);
}

bool WorldServices::advance_engineering(uint64_t id){
    const auto before=engineering(id);
    // 目录交换前须收回实例写权限，避免与正在运行的场景交错。
    if(!host_.idle()||!before||before->complete)return false;
    const auto& r=before->request;
    const auto assets=relocations(r);
    if(!assets)return false;
    auto projects=planetary_engineering_;
    auto grid=supply_networks_;
    const auto step=projects.advance(id,host_.directory_,property_,grid,host_.tick_,*assets);
    if(!step||!grid.consume(r.engine,step->period,{step->spent-before->spent,0,0}))return false;
    if(step->complete){
        // 先在候选目录中撤销被合并星球、重定向家园并校验终点，再统一发布。
        auto next=host_.directory_;
        if(r.target){
            for(const auto& asset:*assets){
                if(asset.kind==Relocation::Kind::instance){
                    if(!next.unmount(asset.id)||!next.remove_instance(asset.id))return false;
                }else if(asset.kind==Relocation::Kind::home){
                    if(!next.set_home(r.owner,r.planet))return false;
                }else return false;
            }
            if(!next.release_planet(r.target)||!next.unplace_planet(r.target)||!next.remove_planet(r.target))return false;
        }
        if(!host_.rules_.can_place_planet(next,r.planet,r.destination)||!next.place_planet(r.planet,r.destination))return false;
        if(r.target){
            property_.forget_planet(r.target);
            offline_.forget_planet(r.target);
        }
        host_.directory_=std::move(next);
        ++checkpoint_revision_;
    }
    planetary_engineering_=std::move(projects);
    supply_networks_=std::move(grid);
    return true;
}
}
