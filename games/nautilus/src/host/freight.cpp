#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <stdexcept>

namespace nautilus {
using business::civilization::commerce::Destination;

std::vector<WorldServices::Consignment> WorldServices::consignments(const InstanceBinding& who)const{
    std::vector<Consignment> result;
    if(!host_.current(who)||host_.directory_.character_owner(who.character_id)!=who.player_id)return result;
    for(const auto& cargo:commerce_.in_transit_for(who.character_id)){
        const auto shipment=supply_networks_.shipment(cargo.shipment);
        if(!shipment)continue;
        const auto terms=order(cargo.order)->terms;
        const auto seller=host_.online_.find(host_.directory_.character_owner(terms.seller));
        result.push_back({cargo.delivery,terms.due_at,*shipment,
            seller!=host_.online_.end()&&seller->second.character_id==terms.seller});
    }
    return result;
}

std::vector<WorldServices::Parcel> WorldServices::parcels(const InstanceBinding& who)const{
    std::vector<Parcel> result;
    if(!host_.current(who)||host_.directory_.character_owner(who.character_id)!=who.player_id)return result;
    for(const auto& [delivery,status]:inbox(who.player_id)){
        if(status!=gamekit::mail::Attachment::pending)continue;
        const auto cargo=commerce_.freight(delivery);
        if(!cargo||cargo->state!=Destination::mail)continue;
        const auto terms=order(cargo->order)->terms;
        if(terms.buyer==who.character_id)result.push_back({delivery,cargo->order,terms.item,cargo->quantity});
    }
    return result;
}

std::optional<business::civilization::payments::PaymentView> WorldServices::payment(uint64_t id)const{
    const auto contract=order(id);
    if(!contract)return {};
    const auto buyer=contract->terms.buyer;
    const auto at=host_.residence(buyer);
    if(at&&host_.instance_busy(at->instance_id))return {};
    return payments_.payment_view(id,host_.capture_character(buyer).gold);
}

std::optional<WorldServices::Shipment> WorldServices::dispatch_order(const InstanceBinding& seller,
        const InstanceBinding& carrier,uint64_t id,uint64_t delivery,uint32_t quantity,uint64_t revision,
        uint64_t destination,uint64_t period){
    const auto* scene=managed_surface(seller);
    const auto contract=order(id);
    if(!scene||!contract||seller.character_id!=contract->terms.seller||seller.address!=carrier.address||
       !host_.writable_character(carrier)||revision!=contract->terms.revision)return {};
    const auto buyer=host_.directory_.character_owner(contract->terms.buyer);
    if(!buyer||buyer==seller.player_id||buyer==carrier.player_id||carrier.player_id==seller.player_id||
       host_.directory_.character_owner(carrier.character_id)!=carrier.player_id||
       host_.directory_.character_owner(seller.character_id)!=seller.player_id)return {};
    if(const auto prior=commerce_.freight(delivery)){
        if(prior->order!=id||prior->carrier!=carrier.character_id||prior->quantity!=quantity||
           prior->destination!=destination||prior->period!=period||prior->planet!=scene->planet_id())return {};
        return supply_networks_.shipment(prior->shipment);
    }
    auto network=supply_networks_;
    auto orders=commerce_;
    const auto shipment=network.dispatch(destination,period,quantity,host_.tick_);
    if(!shipment||shipment->planet!=scene->planet_id()||
       !orders.consign(id,delivery,carrier.character_id,period,*shipment,host_.tick_,payments_))return {};
    // 只有仓站预约、合同和卖方实物同时成立才发布在途记录。
    const business::simulation::items::Material material{contract->terms.item,quantity};
    if(!host_.writable_character(seller)->consume(seller.character_id,{&material,1},[]{return true;}))return {};
    supply_networks_=std::move(network);
    commerce_=std::move(orders);
    ++checkpoint_revision_;
    return shipment;
}

bool WorldServices::deliver_order(const InstanceBinding& carrier,uint64_t delivery){
    const auto cargo=commerce_.freight(delivery);
    if(!host_.writable_character(carrier)||!cargo||cargo->carrier!=carrier.character_id||
       host_.directory_.character_owner(carrier.character_id)!=carrier.player_id)return false;
    if(cargo->state!=Destination::transit)return cargo->state!=Destination::returned;
    if(host_.directory_.mounts().at(carrier.address.instance_id).planet_id!=cargo->planet)return false;
    const auto terms=order(cargo->order)->terms;
    const auto buyer=host_.directory_.character_owner(terms.buyer);
    const auto seller=host_.online_.find(host_.directory_.character_owner(terms.seller));
    if(!buyer||seller==host_.online_.end()||seller->second.character_id!=terms.seller)return false;
    auto* payee=host_.writable_character(seller->second);
    const auto balance=payment(cargo->order);
    if(!payee||!balance||host_.tick_>=terms.due_at)return false;
    const auto current=supply_networks_.shipment(cargo->shipment);
    if(!current)return false;
    if(current->path.empty()){
        if(supply_networks_.reroute(cargo->shipment,host_.tick_))++checkpoint_revision_;
        return false;
    }
    auto network=supply_networks_;
    const auto arrived=network.arrive(cargo->shipment,host_.tick_);
    if(!arrived)return false;
    auto orders=commerce_;
    auto ledger=payments_;
    const auto accept=[&](const std::string& item,uint32_t quantity,const auto& receipt){
        if(!payee->settle_gold(terms.seller,receipt.payee_before,receipt.payee_after))return Destination::transit;
        const auto online=host_.online_.find(buyer);
        if(online!=host_.online_.end()&&online->second.character_id==terms.buyer&&online->second.address==carrier.address){
            auto* recipient=host_.writable_character(online->second);
            if(recipient&&recipient->grant_item(terms.buyer,item,quantity))return Destination::inventory;
        }
        // 离线、异地或满包只登记一份附件。登记失败则撤回卖方入账，保留原运单。
        if(social_.deliver(host_.directory_,delivery,buyer,true))return Destination::mail;
        if(!payee->settle_gold(terms.seller,receipt.payee_after,receipt.payee_before))
            throw std::logic_error("交割失败，无法撤回卖方货款");
        return Destination::transit;
    };
    if(!orders.receive(delivery,*arrived,host_.tick_,ledger,balance->available,
                       payee->capture(terms.seller).gold,accept))return false;
    supply_networks_=std::move(network);
    commerce_=std::move(orders);
    payments_=std::move(ledger);
    ++checkpoint_revision_;
    return true;
}

bool WorldServices::claim_delivery(const InstanceBinding& buyer,uint64_t delivery){
    auto* domain=host_.writable_character(buyer);
    const auto cargo=commerce_.freight(delivery);
    if(!domain||!cargo||cargo->state!=Destination::mail||
       host_.directory_.character_owner(buyer.character_id)!=buyer.player_id)return false;
    const auto terms=order(cargo->order)->terms;
    if(terms.buyer!=buyer.character_id)return false;
    const auto result=social_.claim(delivery,buyer.player_id,[&](auto,auto){
        return domain->grant_item(terms.buyer,terms.item,cargo->quantity);
    });
    if(result!=gamekit::mail::ClaimResult::claimed)return false;
    ++checkpoint_revision_;
    return true;
}
}
