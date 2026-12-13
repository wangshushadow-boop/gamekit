#include "nautilus/business/civilization/payments.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::payments {
namespace {

// 角色钱包只存可用额。按本次余额快照和指定托管单的余款试算，不保留第二份角色余额。
bool settle(PaymentPlan& plan,uint64_t frozen){
    gamekit::economy::EconomyManager accounts;
    if(accounts.register_currency("gold")!=ECONOMY_OK)return false;
    const auto payer=accounts.create_wallet("gold").value;
    const auto payee=accounts.create_wallet("gold").value;
    if(plan.payer_before&&accounts.deposit(1,payer,plan.payer_before)!=ECONOMY_OK)return false;
    if(plan.payee_before&&accounts.deposit(2,payee,plan.payee_before)!=ECONOMY_OK)return false;
    if(frozen&&(accounts.deposit(3,payer,frozen)!=ECONOMY_OK||
               accounts.freeze(4,payer,frozen)!=ECONOMY_OK))return false;
    const auto amount=plan.amount;
    switch(plan.operation){
    case Operation::payment:
        if(accounts.transfer(5,payer,payee,amount)!=ECONOMY_OK)return false;
        break;
    case Operation::freeze:
        if(accounts.freeze(5,payer,amount)!=ECONOMY_OK)return false;
        break;
    case Operation::delivery:
        if(accounts.transfer_frozen(5,4,payer,payee,amount)!=ECONOMY_OK)return false;
        break;
    case Operation::release:
        if(accounts.release(5,4,payer)!=ECONOMY_OK)return false;
        break;
    case Operation::refund:
        if(plan.quote.payee){
            if(accounts.transfer(5,payee,payer,amount)!=ECONOMY_OK)return false;
        }else if(accounts.deposit(5,payer,amount)!=ECONOMY_OK)return false;
        break;
    }
    plan.payer_after=accounts.available(payer).value;
    plan.payee_after=plan.quote.payee?accounts.available(payee).value:0;
    return true;
}

} // namespace

std::optional<PaymentPlan> Service::plan_payment(uint64_t id,Quote submitted,Quote current,
        uint64_t payer,std::optional<uint64_t> payee){
    return post({id,Operation::payment,submitted,0,submitted.amount,payer,0},&current,payee);
}

std::optional<PaymentPlan> Service::plan_freeze(uint64_t id,Quote submitted,Quote current,
        uint64_t payer,std::optional<uint64_t> payee){
    return post({id,Operation::freeze,submitted,0,submitted.amount,payer,0},&current,payee);
}

std::optional<PaymentPlan> Service::plan_delivery(uint64_t id,uint64_t source,uint64_t amount,
        uint64_t payer,std::optional<uint64_t> payee){
    return post({id,Operation::delivery,{},source,amount,payer,0},nullptr,payee);
}

std::optional<PaymentPlan> Service::plan_release(uint64_t id,uint64_t source,
        uint64_t payer,std::optional<uint64_t> payee){
    return post({id,Operation::release,{},source,0,payer,0},nullptr,payee);
}

std::optional<PaymentPlan> Service::plan_refund(uint64_t id,uint64_t source,uint64_t amount,
        uint64_t payer,std::optional<uint64_t> payee){
    return post({id,Operation::refund,{},source,amount,payer,0},nullptr,payee);
}

std::optional<PaymentPlan> Service::post(PaymentPlan plan,const Quote* current,std::optional<uint64_t> payee){
    const auto op=plan.operation;
    if(!plan.request_id)return {};
    // 重试只核对请求，不重新报价，也不以重试时的余额覆盖原流水。
    if(auto old=receipt(plan.request_id)){
        if(old->operation!=op||old->source!=plan.source||(current&&old->quote!=plan.quote)||
           (op!=Operation::release&&old->amount!=plan.amount))return {};
        old->replayed=true;
        return old;
    }
    Entry* source=nullptr;
    if(current){
        const auto& q=plan.quote;
        if(q!=*current||!q.payer||q.payer==q.payee||!q.amount||!q.revision||
           (q.purpose==Purpose::planet&&(!q.subject||q.payee))||
           q.purpose<Purpose::trade||q.purpose>Purpose::research)return {};
    }else{
        auto it=entries_.find(plan.source);
        if(it==entries_.end())return {};
        source=&it->second;
        plan.quote=source->plan.quote;
        const auto original=source->plan.operation;
        if(op==Operation::refund){
            if((original!=Operation::payment&&original!=Operation::delivery)||
               plan.amount>source->plan.amount-source->refunded)return {};
        }else{
            if(original!=Operation::freeze||!source->frozen)return {};
            if(op==Operation::release)plan.amount=source->frozen;
        }
    }
    plan.payee_before=payee.value_or(0);
    if(!plan.amount||(plan.quote.payee&&!payee)||(!plan.quote.payee&&plan.payee_before))return {};
    if(!settle(plan,source?source->frozen:0))return {};

    auto& entry=entries_.emplace(plan.request_id,Entry{plan}).first->second;
    order_.push_back(plan.request_id);
    switch(op){
    case Operation::payment:entry.delivered=plan.amount;break;
    case Operation::freeze:entry.frozen=plan.amount;break;
    case Operation::delivery:
        source->frozen-=plan.amount;
        source->delivered+=plan.amount;
        entry.delivered=plan.amount;
        break;
    case Operation::release:
        source->frozen=0;
        source->released=plan.amount;
        break;
    case Operation::refund:
        source->refunded+=plan.amount;
        if(source->plan.operation==Operation::delivery)
            entries_.at(source->plan.source).refunded+=plan.amount;
        break;
    }
    return plan;
}

std::optional<PaymentPlan> Service::receipt(uint64_t id)const{
    auto it=entries_.find(id);
    if(it==entries_.end())return {};
    return it->second.plan;
}

std::optional<PaymentView> Service::payment_view(uint64_t id,uint64_t payer_gold)const{
    auto it=entries_.find(id);
    if(it==entries_.end())return {};
    const auto& e=it->second;
    return PaymentView{e.plan.quote,payer_gold,e.frozen,e.delivered,e.released,e.refunded};
}

bool Service::valid_for(const std::function<bool(uint64_t)>& valid_character)const{
    for(const auto& [id,entry]:entries_){
        const auto& q=entry.plan.quote;
        if(!valid_character(q.payer)||(q.payee&&!valid_character(q.payee)))return false;
    }
    return true;
}

bool Service::references(uint64_t character)const{
    return character&&!valid_for([character](uint64_t id){return character!=id;});
}

YAML::Node Service::save()const{
    YAML::Node rows(YAML::NodeType::Sequence);
    for(auto id:order_){
        const auto& p=entries_.at(id).plan;
        YAML::Node row;
        row["request_id"]=id;
        row["operation"]=static_cast<unsigned>(p.operation);
        row["source"]=p.source;
        row["amount"]=p.amount;
        row["payer"]=p.quote.payer;
        row["payee"]=p.quote.payee;
        row["quoted_amount"]=p.quote.amount;
        row["revision"]=p.quote.revision;
        row["subject"]=p.quote.subject;
        row["purpose"]=static_cast<unsigned>(p.quote.purpose);
        row["payer_before"]=p.payer_before;
        row["payer_after"]=p.payer_after;
        row["payee_before"]=p.payee_before;
        row["payee_after"]=p.payee_after;
        rows.push_back(row);
    }
    return rows;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        // 按提交次序重演成功请求，重建托管余款、退款上限和去重索引。
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=14)return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            if(value("operation")>static_cast<unsigned>(Operation::refund)||
               value("purpose")>static_cast<unsigned>(Purpose::research))return false;
            const Quote quote{value("payer"),value("payee"),value("quoted_amount"),value("revision"),
                              value("subject"),static_cast<Purpose>(value("purpose"))};
            const auto op=static_cast<Operation>(value("operation"));
            const auto source=value("source"),amount=value("amount");
            const bool initial=op==Operation::payment||op==Operation::freeze;
            if(initial&&(source||amount!=quote.amount))return false;
            const auto result=candidate.post({value("request_id"),op,quote,source,amount,value("payer_before"),0},
                initial?&quote:nullptr,value("payee_before"));
            if(!result||result->replayed||result->quote!=quote||result->amount!=amount||
               result->payer_after!=value("payer_after")||result->payee_after!=value("payee_after"))return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::payments
