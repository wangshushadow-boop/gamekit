#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
void GameHost::advance_services(){
    if(!services_->world_events_.advance(tick_))throw std::logic_error("事件时钟无法推进");
    if(services_->current_event())services_->schedule_boss();
    if(!services_->law_enforcement_.advance(tick_))throw std::logic_error("治安时钟无法推进");
    if(!services_->diplomacy_.advance(tick_))throw std::logic_error("外交时钟无法推进");
}
bool WorldServices::create_ship(uint64_t id,InstanceAddress at,size_t seats,std::vector<uint64_t> cargo){
    if(!host_.directory_.valid_address(at)||host_.instance_busy(at.instance_id)||
       !vehicles_.create(id,at,seats,std::move(cargo)))return false;
    ++checkpoint_revision_;
    return true;
}
std::optional<WorldServices::Vehicle> WorldServices::ship(uint64_t id)const{return vehicles_.view(id);}

bool WorldServices::board_patrol(const InstanceBinding& who){
    const auto& directory=host_.directory_;
    if(!host_.current(who)||directory.kind(who.address.instance_id)!=SceneKind::space||
       active_contest(who.player_id)||vehicles_.aboard(who.character_id))return false;
    auto fleet=vehicles_;
    auto travel=space_travel_;
    const auto id=patrol_id(who.character_id);
    if(const auto vessel=patrol(who.character_id)){
        // 回收上次登陆后留在地表的空艇，同时释放原泊位。任何在船乘员都使调度失效。
        if(vessel->seats.size()!=1||vessel->driver()||!vessel->cargo.empty())return false;
        if(vessel->address!=who.address){
            if(!fleet.transfer(*vessel,who.address))return false;
            travel.undock(id);
        }
    }else if(!fleet.create(id,who.address,1))return false;
    for(const auto& [instance,mount]:directory.mounts()){
        if(mount.universe_id!=who.address.universe_id||!mount.planet_id||
           directory.owner(mount.planet_id)!=who.player_id||directory.kind(instance)!=SceneKind::surface)continue;
        // 私星仅有一个地表实例。星主在当前太空港登记一条专用单向航段。
        if(!travel.set_route((1ULL<<60)|instance,who.address,{mount.universe_id,instance},0,0))return false;
    }
    std::swap(fleet,vehicles_);
    if(!board(who,id,0,0,0)){
        std::swap(fleet,vehicles_);
        return false;
    }
    space_travel_=std::move(travel);
    return true;
}

bool WorldServices::board(const InstanceBinding& who,uint64_t id,size_t seat,double distance_m,double reach_m){
    if(!host_.current(who)||host_.instance_busy(who.address.instance_id))return false;
    const auto actor=business::simulation::characters::control_view(host_.directory_,host_.rules_.config().control_access,
        who.player_id,who.character_id,host_.capture_character(who.character_id),0.);
    if(!actor||!actor->eligible||actor->life_state!=business::simulation::characters::LifeState::alive)return false;
    const business::expedition::vehicles::Eligibility current{who.address,true,true,distance_m,reach_m};
    const auto plan=vehicles_.plan_board(id,seat,who.character_id,current);
    if(!plan||!vehicles_.commit(*plan,current))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::disembark(const InstanceBinding& who,uint64_t id){
    if(!host_.current(who)||host_.instance_busy(who.address.instance_id)||!vehicles_.leave(id,who.character_id))return false;
    ++checkpoint_revision_;
    return true;
}
WorldServices::Relation WorldServices::relation(uint64_t first,uint64_t second)const{
    return diplomacy_.relation_view(first,second);
}
bool WorldServices::sign(const InstanceBinding& who,const business::community::diplomacy::Treaty& treaty,
                         std::optional<InstanceBinding> partner){
    if(!host_.current(who)||who.player_id!=treaty.proposer.player)return false;
    if(treaty.term!=Term::war&&(!partner||!host_.current(*partner)||partner->player_id!=treaty.partner.player))return false;
    if(!diplomacy_.sign(host_.directory_,social_,host_.organizations(),treaty))return false;
    ++checkpoint_revision_;
    return true;
}
}
