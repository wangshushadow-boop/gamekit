#include "nautilus/game_host.hpp"
#include <algorithm>
#include "nautilus/world_services.hpp"

namespace nautilus {
std::optional<WorldServices::Quest> WorldServices::accept_daily(const InstanceBinding& who,uint64_t desk){
    const auto office=venue(who,desk);
    if(!office||!office->venue.open||office->venue.fee||
       office->venue.kind!=business::civilization::city_services::Kind::quests||!host_.writable_character(who))return {};
    // 主城按世界时钟换日，换星球和重连均不重新发放。受理时固定奖励物品。
    const auto& items=host_.documents_.rules.at("items");
    return quests_.accept_daily(who.character_id,survey_day(),
                                {items["inventory"]["roles"]["seed"].as<std::string>(),1});
}
bool WorldServices::accept_survey(const InstanceBinding& who,uint64_t round,uint64_t target,QuestReward reward,
                                  std::optional<business::expedition::quests::Sample> sample){
    const auto* domain=host_.writable_character(who);
    return domain&&domain->valid_item(reward.item_definition_id)&&(!sample||domain->tradable_stack(sample->item_definition_id))&&
           quests_.accept(who.character_id,round,target,std::move(reward),std::move(sample));
}
std::optional<WorldServices::Quest> WorldServices::quest(uint64_t character,uint64_t round)const{
    return quests_.view(character,round);
}
bool WorldServices::deliver_sample(const InstanceBinding& who,uint64_t round){
    auto* domain=host_.writable_character(who);
    if(!domain||!quests_.deliver_sample(who.character_id,round,[&](const auto& sample){
        const business::simulation::items::Material material{sample.item_definition_id,sample.quantity};
        return domain->consume(who.character_id,{&material,1},[]{return true;});
    }))return false;
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::claim_survey(const InstanceBinding& who,uint64_t round){
    auto* domain=host_.writable_character(who);
    if(!domain)return false;
    if(!quests_.claim(who.character_id,round,[&](const auto& reward){
        return domain->grant_item(who.character_id,reward.item_definition_id,reward.quantity);
    }))return false;
    ++checkpoint_revision_;
    return true;
}

bool WorldServices::set_route(uint64_t id,InstanceAddress from,InstanceAddress to,int64_t cost,uint32_t risk,
                              bool open,bool wormhole){
    return host_.directory_.valid_address(from)&&host_.rules_.can_travel(host_.directory_,from,to)&&
        space_travel_.set_route(id,from,to,cost,risk,open,wormhole);
}
std::optional<WorldServices::Route> WorldServices::voyage(const InstanceBinding& who,uint64_t id,
                                                         InstanceAddress destination,uint64_t berth)const{
    const auto vessel=ship(id);
    if(!host_.current(who)||!vessel||vessel->driver()!=who.character_id||vessel->address!=who.address)return {};
    return space_travel_.plan_voyage(host_.directory_,*vessel,destination,berth,host_.directory_.revision());
}
std::vector<WorldServices::Route> WorldServices::shuttle_routes(const InstanceBinding& pilot)const{
    std::vector<Route> routes;
    // 班船逐站停靠，驾驶员确认每段航费，不能跳过中途站。
    for(const auto& [id,mount]:host_.directory_.mounts()){
        const InstanceAddress to{mount.universe_id,id};
        if(!space_travel_.direct_route(pilot.address,to)||!host_.directory_.selectable(to))continue;
        if(auto plan=voyage(pilot,shuttle_id,to,1);plan&&plan->itinerary.size()==1)
            routes.push_back(std::move(*plan));
    }
    return routes;
}
bool WorldServices::sail(const InstanceBinding& who,const Route& plan,size_t capacity,uint64_t request){
    auto* domain=host_.writable_character(who);
    if(!domain||!request||payments_.receipt(request)||commerce_.freight(request)||plan.cost<0||
       voyage(who,plan.ship.ship,plan.destination,plan.berth)!=plan)return false;
    std::vector<InstanceBinding> crew;
    for(auto character:plan.ship.crew()){
        const auto found=std::ranges::find_if(host_.online_,[&](const auto& row){
            return row.second.character_id==character;
        });
        if(found==host_.online_.end()||found->second.address!=who.address)return false;
        crew.push_back(found->second);
    }
    auto travel=space_travel_;
    auto fleet=vehicles_;
    if(!travel.commit(host_.directory_,plan.ship,plan,capacity)||!fleet.transfer(plan.ship,plan.destination))return false;
    std::optional<business::community::warfare::Service> ground;
    if(plan.ship.ship==patrol_id(who.character_id)){
        // 星主先返航，进攻方后到。两次登陆分别只交接驾驶者本人，第二次同时启动地面战。
        const auto battle=active_contest(who.player_id);
        if(!battle||!battle->response_id||battle->landed||battle->target.instance!=plan.destination.instance_id||
           crew.size()!=1||plan.itinerary.size()!=1||host_.capture_character(who.character_id).hp<=0||
           !fleet.leave(plan.ship.ship,who.character_id))return false;
        if(who.player_id==battle->attacker){
            const auto owner=host_.online_.find(battle->owner);
            if(owner==host_.online_.end()||owner->second.address!=plan.destination||
               !host_.writable_character(owner->second)||vehicles_.aboard(owner->second.character_id)||
               host_.capture_character(owner->second.character_id).hp<=0)return false;
            const auto permit=access(who.player_id,battle->target.planet,Action::attack);
            ground=warfare_;
            if(!ground->land(battle->target,battle->participants,property_,
                {host_.directory_,social_,host_.organizations(),diplomacy_},permit,law_enforcement_))return false;
        }
    }
    auto ledger=payments_;
    std::optional<business::civilization::payments::PaymentPlan> fare;
    if(plan.cost){
        const Quote quote{who.character_id,0,static_cast<uint64_t>(plan.cost),plan.route_revision,plan.ship.ship};
        fare=ledger.plan_payment(request,quote,quote,domain->capture(who.character_id).gold);
        if(!fare||!domain->settle_gold(who.character_id,fare->payer_before,fare->payer_after))return false;
    }
    // 驾驶员的余额随角色一起交接，失败时原场景仍持有钱包。
    auto refund=[&]{
        if(fare&&!domain->settle_gold(who.character_id,fare->payer_after,fare->payer_before))
            throw std::logic_error("航费回滚失败");
    };
    bool moved;
    try{moved=host_.transfer_group(crew,plan.destination).has_value();}
    catch(...){refund();throw;}
    if(!moved){refund();return false;}
    space_travel_=std::move(travel);
    vehicles_=std::move(fleet);
    payments_=std::move(ledger);
    if(ground){
        warfare_=std::move(*ground);
        prepare_battles();
    }
    ++checkpoint_revision_;
    return true;
}
}
