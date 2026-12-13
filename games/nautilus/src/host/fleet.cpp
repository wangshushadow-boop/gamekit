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
