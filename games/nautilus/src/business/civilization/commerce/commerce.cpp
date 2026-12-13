#include "nautilus/business/civilization/commerce.hpp"
#include "gamekit/market/market.hpp"
#include <algorithm>
#include <set>
#include <utility>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::commerce {
namespace {
using namespace gamekit::contract;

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
    if(!quote)return {};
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
    if(it==orders_.end())return {};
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
                     order.release_id!=0};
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
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    std::set<uint64_t> requests;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=13||!row["deliveries"].IsSequence())return false;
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
            candidate.orders_.emplace(t.order_id,std::move(order));
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::commerce
