#include "nautilus/business/civilization/commerce.hpp"
#include "nautilus/business/community/social.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include "gamekit/market/market.hpp"
#include <algorithm>
#include <set>
#include <utility>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::commerce {
namespace {
using namespace gamekit::contract;
using industry::supply_networks::Shipment;

bool matches(const Freight& cargo,const Shipment& shipment){
    return cargo.shipment==shipment.id&&cargo.planet==shipment.planet&&cargo.origin==shipment.origin&&
        cargo.destination==shipment.destination&&cargo.quantity==shipment.load;
}

// 双方定向交易按卖方先挂单撮合。市场同时校验单价、数量和总价上限。
std::optional<payments::Quote> match_quote(const commerce::Terms& t){
    using namespace gamekit::market;
    if(!t.order_id||t.item.empty()||!t.revision||t.issued_at>=t.due_at||
       t.ask>INT64_MAX||t.bid>INT64_MAX)return {};
    OrderBook book;
    if(!book.place(t.seller,Side::sell,static_cast<int64_t>(t.ask),t.quantity)||
       !book.place(t.buyer,Side::buy,static_cast<int64_t>(t.bid),t.quantity))return {};
    std::optional<payments::Quote> quote;
    if(book.match([&](const Trade& trade){
        quote=payments::Quote{trade.buyer,trade.seller,static_cast<uint64_t>(trade.unit_price*trade.quantity),
                              t.revision,t.order_id};
        return true;
    })!=MatchResult::filled)return {};
    return quote;
}

Contract make_contract(const commerce::Terms& t){
    return Contract({t.order_id,t.buyer,t.seller,t.quantity,t.issued_at,t.due_at});
}

payments::Quote signed_quote(const commerce::Terms& t){
    return {t.buyer,t.seller,t.ask*t.quantity,t.revision,t.order_id};
}
} // namespace

std::optional<payments::PaymentPlan> Service::plan_order(const commerce::Terms& t,payments::Service& ledger,
        uint64_t buyer_gold,uint64_t seller_gold){
    const auto quote=match_quote(t);
    if(!quote||freight_.contains(t.order_id))return {};
    const auto it=orders_.find(t.order_id);
    if((it!=orders_.end())!=ledger.receipt(t.order_id).has_value()||
       (it!=orders_.end()&&it->second.terms!=t))return {};
    auto plan=ledger.plan_freeze(t.order_id,signed_quote(t),*quote,buyer_gold,seller_gold);
    if(plan&&!plan->replayed)orders_.emplace(t.order_id,Order{t,make_contract(t)});
    return plan;
}

std::optional<payments::PaymentPlan> Service::plan_fulfillment(uint64_t id,uint64_t delivery_id,
        uint32_t quantity,uint64_t revision,uint64_t now,payments::Service& ledger,
        uint64_t buyer_gold,uint64_t seller_gold,const Transfer& transfer){
    const auto order=order_view(id);
    if(!order||freight_.contains(delivery_id)||(order->pending_delivery&&!ledger.receipt(delivery_id)))return {};
    return settle(id,delivery_id,quantity,revision,now,ledger,buyer_gold,seller_gold,transfer);
}

std::optional<payments::PaymentPlan> Service::settle(uint64_t id,uint64_t delivery_id,
        uint32_t quantity,uint64_t revision,uint64_t now,payments::Service& ledger,
        uint64_t buyer_gold,uint64_t seller_gold,const Transfer& transfer){
    const auto it=orders_.find(id);
    if(it==orders_.end()||it->second.terms.revision!=revision)return {};
    const auto& t=it->second.terms;
    auto contract=it->second.contract;
    const auto advance=contract.advance(now);
    const auto result=contract.deliver(t.seller,delivery_id,quantity);
    const bool replayed=result==DeliveryResult::duplicate;
    if(result==DeliveryResult::rejected||(!replayed&&advance==AdvanceResult::rejected))return {};

    // 先在副本上试算，满包或缺货时允许原编号重试。
    auto candidate=ledger;
    auto plan=candidate.plan_delivery(delivery_id,id,t.ask*quantity,buyer_gold,seller_gold);
    if(!plan||plan->quote!=signed_quote(t)||plan->replayed!=replayed)return {};
    if(plan->replayed)return plan;
    if(!transfer||!transfer(t.item,quantity,*plan))return {};
    it->second.contract=std::move(contract);
    ledger=std::move(candidate);
    return plan;
}

std::optional<payments::PaymentPlan> Service::plan_expiry(uint64_t id,uint64_t request_id,uint64_t now,
        payments::Service& ledger,uint64_t buyer_gold,uint64_t seller_gold){
    const auto it=orders_.find(id);
    if(it==orders_.end()||freight_.contains(request_id))return {};
    auto& order=it->second;
    auto contract=order.contract;
    if(order.release_id){
        if(order.release_id!=request_id)return {};
    }else if(contract.advance(now)!=AdvanceResult::breached)return {};
    auto candidate=ledger;
    auto plan=candidate.plan_release(request_id,id,buyer_gold,seller_gold);
    const auto& t=order.terms;
    if(!plan||plan->quote!=signed_quote(t)||
       plan->amount!=(t.quantity-contract.delivered())*t.ask||plan->replayed!=(order.release_id!=0))return {};
    if(plan->replayed)return plan;
    if(order.pending_delivery){
        freight_.at(order.pending_delivery).state=Destination::returned;
        order.pending_delivery=0;
    }
    order.release_id=request_id;
    order.contract=std::move(contract);
    ledger=std::move(candidate);
    return plan;
}

std::optional<OrderView> Service::order_view(uint64_t id)const{
    const auto it=orders_.find(id);
    if(it==orders_.end())return {};
    const auto& order=it->second;
    return OrderView{order.terms,order.terms.quantity-static_cast<uint32_t>(order.contract.delivered()),
                     order.release_id!=0,order.pending_delivery};
}

std::vector<OrderView> Service::orders_for(uint64_t character)const{
    std::vector<OrderView> result;
    // 未结订单始终可操作，历史仅展示最近八笔。
    unsigned history=0;
    for(auto it=orders_.rbegin();it!=orders_.rend();++it){
        const auto& t=it->second.terms;
        if(t.buyer!=character&&t.seller!=character)continue;
        const auto view=*order_view(t.order_id);
        if((!view.remaining||view.expired)&&++history>8)continue;
        result.push_back(view);
    }
    return result;
}

std::vector<Freight> Service::in_transit_for(uint64_t carrier)const{
    std::vector<Freight> result;
    for(const auto& [id,cargo]:freight_)
        if(cargo.carrier==carrier&&cargo.state==Destination::transit)result.push_back(cargo);
    return result;
}

bool Service::consign(uint64_t id,uint64_t delivery,uint64_t carrier,uint64_t period,const Shipment& shipment,
                      uint64_t now,const payments::Service& ledger){
    const auto order=order_view(id);
    if(!order||order->expired||order->pending_delivery||!carrier||!delivery||!period||
       carrier==order->terms.seller||carrier==order->terms.buyer||ledger.receipt(delivery)||
       shipment.load<=0||shipment.load>order->remaining||shipment.path.empty()||
       now<order->terms.issued_at||shipment.arrival_tick<=now||shipment.arrival_tick>=order->terms.due_at||
       in_transit(shipment.id))return false;
    if(!freight_.emplace(delivery,Freight{id,delivery,carrier,shipment.id,shipment.planet,shipment.origin,
        shipment.destination,period,static_cast<uint32_t>(shipment.load)}).second)return false;
    orders_.at(id).pending_delivery=delivery;
    return true;
}

std::optional<Freight> Service::freight(uint64_t id)const{
    const auto it=freight_.find(id);
    if(it==freight_.end())return {};
    return it->second;
}
bool Service::in_transit(uint64_t id)const{
    for(const auto& [key,cargo]:freight_)
        if(cargo.shipment==id&&cargo.state==Destination::transit)return true;
    return false;
}
bool Service::references_carrier(uint64_t id)const{
    for(const auto& [key,cargo]:freight_)if(cargo.carrier==id)return true;
    return false;
}

bool Service::receive(uint64_t delivery,const Shipment& shipment,uint64_t now,payments::Service& ledger,
                      uint64_t buyer_gold,uint64_t seller_gold,const Receive& receive){
    const auto it=freight_.find(delivery);
    if(it==freight_.end()||!matches(it->second,shipment)||shipment.path.empty()||
       shipment.arrival_tick>now||!receive)return false;
    auto& cargo=it->second;
    auto& order=orders_.at(cargo.order);
    if(order.pending_delivery!=delivery)return false;
    const auto plan=settle(cargo.order,delivery,cargo.quantity,order.terms.revision,now,ledger,
        buyer_gold,seller_gold,[&](const auto& item,uint32_t count,const auto& payment){
            const auto result=receive(item,count,payment);
            if(result!=Destination::inventory&&result!=Destination::mail)return false;
            cargo.state=result;
            return true;
        });
    if(!plan||plan->replayed)return false;
    order.pending_delivery=0;
    return true;
}

bool Service::valid_freight(const payments::Service& ledger,const industry::supply_networks::Service& network,
        const community::social::Service& social,const std::function<uint64_t(uint64_t)>& owner)const{
    auto mail=social.messages();
    for(const auto& [id,cargo]:freight_){
        const auto& terms=orders_.at(cargo.order).terms;
        const auto buyer=owner(terms.buyer),seller=owner(terms.seller),carrier=owner(cargo.carrier);
        if(!buyer||!seller||!carrier||buyer==seller||buyer==carrier||seller==carrier)return false;
        const auto shipment=network.shipment(cargo.shipment);
        if(cargo.state==Destination::transit){
            if(!shipment||!matches(cargo,*shipment)||ledger.receipt(id))return false;
        }else{
            const bool paid=cargo.state!=Destination::returned;
            if(shipment||ledger.receipt(id).has_value()!=paid)return false;
        }
        if(cargo.state==Destination::mail){
            const auto it=mail.find(id);
            if(it==mail.end()||it->second.recipient!=buyer||
               it->second.attachment==gamekit::mail::Attachment::none)return false;
            mail.erase(it);
        }
    }
    return mail.empty();
}

bool Service::valid_for(const payments::Service& ledger,
        const std::function<bool(const std::string&)>& valid_item)const{
    for(const auto& [id,order]:orders_){
        const auto& t=order.terms;
        const auto view=ledger.payment_view(id,0);
        if(!valid_item(t.item)||!view||view->quote!=signed_quote(t)||
           view->refunded||view->delivered!=order.contract.delivered()*t.ask)return false;
        const auto remainder=view->quote.amount-view->delivered;
        if(view->frozen!=(order.release_id?0:remainder)||view->released!=(order.release_id?remainder:0))return false;
        const auto snapshot=order.contract.capture();
        for(const auto& [key,batch]:snapshot.receipts){
            const auto delivery=ledger.receipt(key);
            if(!delivery||delivery->operation!=payments::Operation::delivery||
               delivery->source!=id||delivery->amount!=batch.quantity*t.ask)return false;
        }
        if(order.release_id){
            const auto release=ledger.receipt(order.release_id);
            if(!release||release->operation!=payments::Operation::release||release->source!=id)return false;
        }
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(const auto& [id,order]:orders_){
        const auto& t=order.terms;
        const auto snapshot=order.contract.capture();
        YAML::Node row;
        row["order_id"]=id;
        row["buyer"]=t.buyer;
        row["seller"]=t.seller;
        row["item"]=t.item;
        row["quantity"]=t.quantity;
        row["ask"]=t.ask;
        row["bid"]=t.bid;
        row["revision"]=t.revision;
        row["issued_at"]=t.issued_at;
        row["due_at"]=t.due_at;
        row["now"]=snapshot.now;
        row["release_id"]=order.release_id;
        YAML::Node deliveries(YAML::NodeType::Sequence);
        for(const auto& [key,batch]:snapshot.receipts){
            YAML::Node delivery;
            delivery["delivery_id"]=key;
            delivery["quantity"]=batch.quantity;
            delivery["tick"]=batch.tick;
            deliveries.push_back(delivery);
        }
        row["deliveries"]=deliveries;
        YAML::Node freight(YAML::NodeType::Sequence);
        for(const auto& [key,cargo]:freight_){
            if(cargo.order!=id)continue;
            YAML::Node line;
            line["delivery"]=key;
            line["shipment"]=cargo.shipment;
            line["carrier"]=cargo.carrier;
            line["planet"]=cargo.planet;
            line["origin"]=cargo.origin;
            line["destination"]=cargo.destination;
            line["period"]=cargo.period;
            line["quantity"]=cargo.quantity;
            line["state"]=static_cast<unsigned>(cargo.state);
            freight.push_back(line);
        }
        row["freight"]=freight;
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    std::set<uint64_t> requests,shipments;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=14||!row["deliveries"].IsSequence()||!row["freight"].IsSequence())return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            const commerce::Terms t{value("order_id"),value("buyer"),value("seller"),row["item"].as<std::string>(),
                row["quantity"].as<uint32_t>(),value("ask"),value("bid"),value("revision"),value("issued_at"),value("due_at")};
            if(!match_quote(t)||!requests.insert(t.order_id).second)return false;
            Order order{t,make_contract(t),value("release_id")};
            if(order.release_id&&!requests.insert(order.release_id).second)return false;
            auto snapshot=order.contract.capture();
            snapshot.now=value("now");
            auto last=t.issued_at;
            for(const auto& batch:row["deliveries"]){
                if(!batch.IsMap()||batch.size()!=3)return false;
                const auto key=batch["delivery_id"].as<uint64_t>();
                if(!requests.insert(key).second)return false;
                const Receipt receipt{batch["quantity"].as<uint64_t>(),batch["tick"].as<uint64_t>()};
                snapshot.receipts.emplace(key,receipt);
                last=std::max(last,receipt.tick);
            }
            if((!order.release_id&&snapshot.now!=last)||!order.contract.restore(std::move(snapshot))||
               (order.contract.status()==Status::breached)!=(order.release_id!=0))return false;
            const auto receipts=order.contract.capture().receipts;
            for(const auto& line:row["freight"]){
                if(!line.IsMap()||line.size()!=9)return false;
                const auto field=[&](const char* key){return line[key].as<uint64_t>();};
                if(field("state")>static_cast<unsigned>(Destination::returned))return false;
                const Freight cargo{t.order_id,field("delivery"),field("carrier"),field("shipment"),
                    field("planet"),field("origin"),field("destination"),field("period"),
                    line["quantity"].as<uint32_t>(),static_cast<Destination>(field("state"))};
                if(!cargo.delivery||!cargo.carrier||!cargo.shipment||!cargo.planet||!cargo.origin||
                   !cargo.destination||cargo.origin==cargo.destination||!cargo.period||!cargo.quantity||
                   !shipments.insert(cargo.shipment).second||
                   !candidate.freight_.emplace(cargo.delivery,cargo).second)return false;
                if(cargo.state==Destination::transit||cargo.state==Destination::returned){
                    if(!requests.insert(cargo.delivery).second||order.pending_delivery||
                       cargo.quantity>t.quantity-order.contract.delivered()||
                       (cargo.state==Destination::returned)!=(order.release_id!=0))return false;
                    order.pending_delivery=cargo.delivery;
                }else if(!receipts.contains(cargo.delivery)||receipts.at(cargo.delivery).quantity!=cargo.quantity)
                    return false;
            }
            if(order.release_id)order.pending_delivery=0;
            candidate.orders_.emplace(t.order_id,std::move(order));
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::commerce
