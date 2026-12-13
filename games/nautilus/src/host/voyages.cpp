#include "nautilus/game_host.hpp"
#include <algorithm>
#include "nautilus/world_services.hpp"

namespace nautilus {
bool WorldServices::accept_survey(const InstanceBinding& who,uint64_t round,uint64_t target,QuestReward reward){
    return host_.writable_character(who)&&host_.detached_.valid_item(reward.item_definition_id)&&
           quests_.accept(who.character_id,round,target,std::move(reward));
}
std::optional<WorldServices::Quest> WorldServices::quest(uint64_t character,uint64_t round)const{
    return quests_.view(character,round);
}
bool WorldServices::claim_survey(const InstanceBinding& who,uint64_t round){
    if(!host_.writable_character(who))return false;
    if(!quests_.claim(who.character_id,round,[&](const auto& reward){
        return host_.grant_item(who,reward.item_definition_id,reward.quantity);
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
bool WorldServices::sail(const InstanceBinding& who,const Route& plan,size_t capacity,uint64_t request){
    auto* domain=host_.writable_character(who);
    if(!domain||!request||payments_.receipt(request)||plan.cost<0||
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
    ++checkpoint_revision_;
    return true;
}
}
