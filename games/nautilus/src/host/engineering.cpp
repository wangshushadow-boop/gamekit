#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus {
namespace {
using Kind=WorldServices::Relocation::Kind;

// 私人星球只有一个持久地表，不能把两套地表作为分线挂在同一颗星上。
InstanceAddress surface_at(const WorldDirectory& directory,uint64_t planet){
    for(const auto& [id,mount]:directory.mounts())
        if(mount.planet_id==planet&&directory.kind(id)==SceneKind::surface)return {mount.universe_id,id};
    return {};
}

bool untouched(const PlanetProgress& surface,const Config& defaults){
    // 只重塑自然生成的地表。仓储、建造、商店和种植等进度尚无安置方案。
    return surface.buildings.empty()&&surface.building_access.empty()&&surface.facilities.empty()&&
        surface.production_history.empty()&&surface.next_job_id==1&&!surface.friendship&&
        surface.merchant_gold==defaults.merchant_gold&&surface.merchant_berries==defaults.merchant_berries&&
        surface.merchant_seeds==defaults.merchant_seeds&&surface.merchant_tool_stock==1&&
        surface.bushes.size()==1&&!surface.bushes.front().ready&&
        std::ranges::all_of(surface.resource_ready,[](double remaining){return remaining==0;});
}
}

bool WorldServices::valid_engine(const EngineeringRequest& request)const{
    const auto engine=building(request.engine);
    return engine&&engine->planet==request.planet&&engine->owner==request.owner&&
        host_.directory_.owner(request.planet)==request.owner;
}

std::optional<std::vector<WorldServices::Relocation>> WorldServices::relocations(const EngineeringRequest& r)const{
    std::vector<Relocation> out;
    if(!valid_engine(r)||law_enforcement_.under_attack(r.planet))return {};
    if(!r.target)return out;
    const auto& directory=host_.directory_;
    const auto to=surface_at(directory,r.planet);
    if(!to.instance_id||directory.owner(r.target)!=r.owner||has_planet_assets(r.target)||
       property_.has_delegations(r.target)||offline_.has_delegations(r.target,host_.tick_*simulation_step_ms))return {};
    auto add=[&](Kind kind,uint64_t id,uint64_t revision){
        out.push_back({kind,id,r.target,r.planet,revision});
    };
    for(const auto& [id,mount]:directory.mounts()){
        if(mount.planet_id!=r.target)continue;
        const InstanceAddress at{mount.universe_id,id};
        if(directory.kind(id)!=SceneKind::surface||directory.instances().at(id).activity!=InstanceActivity::on_demand||
           vehicles_.at(at)||city_services_.references_instance(id)||dungeons_.references_instance(id))return {};
        for(const auto& [tx,receipt]:host_.asset_transactions_)if(receipt.address==at)return {};
        for(const auto& [drop,value]:host_.drops_){
            const auto record=host_.entity(drop);
            if(!record||record->instance_id==id)return {};
        }
        const auto data=host_.scenes_.capture(id);
        const auto& surface=std::get<SurfaceInstanceData>(data);
        if(surface.progress){
            if(host_.scenes_.active(id)&&!host_.surface_scene(id).npc_orders().empty())return {};
            if(host_.scenes_.active(to.instance_id)){
                if(!untouched(*surface.progress,host_.surface_scene(to.instance_id).movement_config()))return {};
            }else if(!untouched(*surface.progress,load_game_config(host_.root_)))return {};
        }else if(surface.generation!=PlanetGeneration{})return {};
        // 首次启用会分配资源实体。空挂载的旧预览不可直接收回已启用的地表。
        add(Kind::instance,id,surface.progress?surface.progress->resource_ids.front():0);
        auto routes=space_travel_;
        const auto changed=routes.redirect_routes(at,to);
        if(!changed)return {};
        for(auto route:*changed)add(Kind::route,route,space_travel_.revision());

        size_t arrivals=0;
        for(const auto& [character,record]:directory.characters()){
            const auto resident=host_.residence(character);
            const auto last=host_.locations_.find(character);
            if(resident!=at&&(last==host_.locations_.end()||last->second.address!=at))continue;
            const auto player=directory.character_owner(character);
            if(!access(player,r.planet,Action::land).allowed||vehicles_.aboard(character))return {};
            if(resident){
                const auto online=host_.online_.find(player);
                if(online==host_.online_.end()||online->second.character_id!=character||online->second.address!=at)return {};
            }
            ++arrivals;
            add(Kind::character,character,record.entity_id);
            const auto assets=host_.capture_character(character);
            for(const auto& stack:assets.stacks)add(Kind::inventory,stack.item_id,stack.quantity);
            for(const auto& gear:assets.equipped)add(Kind::inventory,gear.item_id,1);
        }
        if(arrivals&&!business::simulation::scene_travel::has_capacity(host_.online_,to,
                host_.rules_.config().line_capacity,arrivals))return {};
    }
    if(directory.home(r.owner)==r.target)add(Kind::home,r.owner,directory.revision());
    return out;
}
std::vector<WorldServices::Encounter> WorldServices::encounters(const EngineeringRequest& request)const{
    return planetary_engineering_.encounters(host_.directory_,request);
}
std::optional<WorldServices::EngineeringProject> WorldServices::preview_engineering(
    const InstanceBinding& who,EngineeringRequest request)const{
    if(!host_.idle())return {};
    const auto* scene=managed_surface(who);
    const auto engine=building(request.engine);
    if(!scene||scene->planet_id()!=request.planet||who.player_id!=request.owner||!engine)return {};
    const auto* def=scene->movement_config().industry.construction.building(engine->kind);
    if(!def||!def->planetary_engine)return {};
    if(!request.target&&!host_.rules_.can_place_planet(host_.directory_,request.planet,request.destination))return {};
    const auto assets=relocations(request);
    if(!assets)return {};
    return planetary_engineering_.preview(host_.directory_,property_,request,host_.tick_,*assets);
}
std::optional<WorldServices::EngineeringProject> WorldServices::start_engineering(
    const InstanceBinding& who,const EngineeringProject& proposal){
    if(preview_engineering(who,proposal.request)!=proposal)return {};
    return planetary_engineering_.start(host_.directory_,property_,proposal.request,host_.tick_,proposal.relocations);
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
    if(!host_.idle()||!before||before->complete||before->paused)return false;
    const auto& r=before->request;
    const auto assets=relocations(r);
    if(!assets)return false;
    auto projects=planetary_engineering_;
    auto grid=supply_networks_;
    const auto step=projects.advance(id,host_.directory_,property_,grid,host_.tick_,*assets);
    if(!step||!grid.consume(r.engine,step->period,{step->spent-before->spent,0,0}))return false;
    if(step->complete){
        auto next=host_.directory_;
        auto routes=space_travel_;
        const auto to=surface_at(next,r.planet);
        InstanceAddress retired{};
        std::vector<InstanceBinding> travelers;
        std::vector<uint64_t> offline;
        if(r.target){
            for(const auto& asset:*assets){
                if(asset.kind==Kind::instance){
                    retired={to.universe_id,asset.id};
                    const bool spawn=next.spawn(to.universe_id)==asset.id;
                    if(!routes.redirect_routes(retired,to)||!next.unmount(asset.id)||!next.remove_instance(asset.id)||
                       (spawn&&!next.set_spawn(to.universe_id,to.instance_id)))return false;
                }else if(asset.kind==Kind::home){
                    if(!next.set_home(r.owner,r.planet))return false;
                }else if(asset.kind==Kind::character){
                    if(host_.residence(asset.id))travelers.push_back(host_.online_.at(next.character_owner(asset.id)));
                    else offline.push_back(asset.id);
                }
            }
            if(!next.release_planet(r.target)||!next.unplace_planet(r.target)||!next.remove_planet(r.target))return false;
        }
        if(!host_.rules_.can_place_planet(next,r.planet,r.destination)||!next.place_planet(r.planet,r.destination))return false;
        if(r.target){
            // 先按整组入场顺序试排，离线玩家不用沿用旧星球的坐标。
            std::vector<Pose> reserved;
            if((!offline.empty()||!travelers.empty())&&!host_.scenes_.active(to.instance_id))return false;
            if(!offline.empty()){
                const auto& movement=host_.surface_scene(to.instance_id).movement_system_;
                for(size_t i=0;i<travelers.size()+offline.size();++i){
                    const auto pose=movement.player_spawn(reserved);
                    if(!pose)return false;
                    reserved.push_back(*pose);
                }
            }
            // 最后一个允许失败的步骤。整组接管成功后，角色身份、随身物品和任务随角色保留。
            if(!travelers.empty()&&!host_.move_group(travelers,to))return false;
            for(size_t i=0;i<offline.size();++i)
                host_.locations_.at(offline[i])={to,SurfacePose{reserved[travelers.size()+i],{}}};
            property_.forget_planet(r.target);
            offline_.forget_planet(r.target);
            space_travel_=std::move(routes);
        }
        host_.directory_=std::move(next);
        if(retired.instance_id)host_.scenes_.retire_merged_surface(retired.instance_id);
        ++checkpoint_revision_;
    }
    planetary_engineering_=std::move(projects);
    supply_networks_=std::move(grid);
    return true;
}
}
