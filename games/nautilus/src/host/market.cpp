#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <stdexcept>

namespace nautilus {
namespace {
bool parties(const WorldDirectory& directory,const WorldServices::Terms& terms,
             const InstanceBinding& buyer,const InstanceBinding& seller){
    return terms.buyer==buyer.character_id&&terms.seller==seller.character_id&&buyer.address==seller.address&&
        directory.character_owner(terms.buyer)==buyer.player_id&&directory.character_owner(terms.seller)==seller.player_id;
}
}
std::optional<WorldServices::Order> WorldServices::order(uint64_t id)const{return commerce_.order_view(id);}
std::vector<std::string> WorldServices::trade_goods()const{return host_.detached_.trade_goods();}
std::string WorldServices::trade_item_name(std::string_view item)const{
    if(!host_.detached_.tradable_stack(item))return {};
    return host_.detached_.item_display_name(item);
}
std::vector<WorldServices::Order> WorldServices::orders_for(const InstanceBinding& who)const{
    if(!host_.current(who)||host_.directory_.character_owner(who.character_id)!=who.player_id)return {};
    return commerce_.orders_for(who.character_id);
}
bool WorldServices::trade(const InstanceBinding& buyer,const InstanceBinding& seller,const Terms& terms){
    auto* domain=host_.writable_character(buyer);
    if(!domain||!parties(host_.directory_,terms,buyer,seller)||host_.writable_character(seller)!=domain||
       !domain->tradable_stack(terms.item))return false;
    if(const auto prior=order(terms.order_id))return prior->terms==terms;
    if(terms.issued_at!=host_.tick_)return false;
    auto orders=commerce_;
    auto ledger=payments_;
    const auto plan=orders.plan_order(terms,ledger,domain->capture(terms.buyer).gold,domain->capture(terms.seller).gold);
    if(!plan||plan->replayed||!domain->settle_gold(terms.buyer,plan->payer_before,plan->payer_after))return false;
    commerce_=std::move(orders);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::fulfill(const InstanceBinding& buyer,const InstanceBinding& seller,uint64_t id,
                            uint64_t delivery,uint32_t quantity,uint64_t revision){
    auto* domain=host_.writable_character(buyer);
    const auto contract=order(id);
    if(!domain||!contract||!parties(host_.directory_,contract->terms,buyer,seller)||
       host_.writable_character(seller)!=domain)return false;
    auto orders=commerce_;
    auto ledger=payments_;
    const auto plan=orders.plan_fulfillment(id,delivery,quantity,revision,host_.tick_,ledger,
        domain->capture(buyer.character_id).gold,domain->capture(seller.character_id).gold,
        [&](const auto& item,uint32_t count,const auto& receipt){
            // 货款已在下单时冻结，这里只给卖方入账。
            return domain->deliver(seller.character_id,buyer.character_id,{item,count},[&]{
                return domain->settle_gold(seller.character_id,receipt.payee_before,receipt.payee_after);
            });
        });
    if(!plan)return false;
    if(plan->replayed)return true;
    commerce_=std::move(orders);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return true;
}
bool WorldServices::expire(const InstanceBinding& buyer,const InstanceBinding& seller,uint64_t id,uint64_t request){
    auto* domain=host_.writable_character(buyer);
    const auto contract=order(id);
    if(!domain||!contract||!parties(host_.directory_,contract->terms,buyer,seller)||
       host_.writable_character(seller)!=domain)return false;
    auto orders=commerce_;
    auto ledger=payments_;
    const auto plan=orders.plan_expiry(id,request,host_.tick_,ledger,domain->capture(buyer.character_id).gold,
                                       domain->capture(seller.character_id).gold);
    if(!plan)return false;
    if(plan->replayed)return true;
    const auto pending=commerce_.freight(contract->pending_delivery);
    auto network=supply_networks_;
    if(pending&&!network.cancel(pending->shipment))return false;
    if(!domain->settle_gold(buyer.character_id,plan->payer_before,plan->payer_after))return false;
    if(pending&&!domain->grant_item(seller.character_id,contract->terms.item,pending->quantity)){
        if(!domain->settle_gold(buyer.character_id,plan->payer_after,plan->payer_before))
            throw std::logic_error("退货失败，无法撤回退款");
        return false;
    }
    supply_networks_=std::move(network);
    commerce_=std::move(orders);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return true;
}

bool WorldServices::start_research(const InstanceBinding& who,uint64_t id,const std::vector<Technology>& tech){
    return host_.writable_character(who)&&research_.start_project(id,who.character_id,tech);
}
bool WorldServices::authorize_research(const InstanceBinding& who,uint64_t project,uint64_t member,bool enable){
    return host_.writable_character(who)&&host_.directory_.characters().contains(member)&&
        research_.authorize(project,who.character_id,member,enable);
}
bool WorldServices::research(const InstanceBinding& who,uint64_t project,uint64_t input,uint64_t tech,
                             uint64_t sample,uint32_t quantity){
    auto* domain=host_.writable_character(who);
    const auto fact=discovery(sample);
    if(!domain||!fact||fact->character!=who.character_id||
       host_.directory_.kind(who.address.instance_id)!=SceneKind::surface)return false;
    const auto& roles=host_.surface_scene(who.address.instance_id).movement_config().items.inventory.roles;
    std::string_view item;
    switch(fact->discovery){
        case NAUTILUS_FOUND_WOOD:item=roles.wood;break;
        case NAUTILUS_FOUND_STONE:item=roles.stone;break;
        case NAUTILUS_FOUND_BERRY:item=roles.berry;break;
        default:return false;
    }
    auto next=research_;
    if(!next.advance_research(project,who.character_id,input,tech,*fact,quantity))return false;
    const business::simulation::items::Material material{item,quantity};
    if(!domain->consume(who.character_id,{&material,1},[]{return true;}))return false;
    research_=std::move(next);
    ++checkpoint_revision_;
    return true;
}
std::optional<WorldServices::TechnologyView> WorldServices::technology(uint64_t project,uint64_t tech)const{
    return research_.view(project,tech);
}
bool WorldServices::license(const InstanceBinding& who,uint64_t project,uint64_t tech,uint64_t member,bool enable){
    return host_.writable_character(who)&&host_.directory_.characters().contains(member)&&
        research_.grant(project,who.character_id,tech,member,enable);
}
bool WorldServices::unlocked(uint64_t project,uint64_t tech,uint64_t character)const{
    return research_.allows(project,tech,character);
}
}
