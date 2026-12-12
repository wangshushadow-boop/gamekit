#include "gamekit/economy/economy_manager.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>
namespace gamekit::economy {
namespace {
constexpr auto max_amount=std::numeric_limits<uint64_t>::max();
bool multiply(uint64_t a,uint64_t b,uint64_t& out) noexcept {if(b&&a>max_amount/b)return false;out=a*b;return true;}
void copy_id(char (&out)[64],std::string_view id){std::copy(id.begin(),id.end(),out);out[id.size()]='\0';}
}
bool valid_identifier(std::string_view id) noexcept {
    return !id.empty()&&id.size()<=63&&std::all_of(id.begin(),id.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.';});
}
bool valid_market(const MarketDefinition& m){
    if(m.schema_version!=1||!valid_identifier(m.id)||!valid_identifier(m.currency_id)||m.quotes.empty())return false;
    std::unordered_set<std::string> seen;
    for(const auto& q:m.quotes)if(!valid_identifier(q.item_definition_id)||!seen.insert(q.item_definition_id).second||
        !q.buy_price_minor||!q.sell_price_minor||q.sell_price_minor>q.buy_price_minor)return false;
    return true;
}
Error calculate_price(uint64_t base,uint32_t bps,uint32_t quantity,Price& out) noexcept {
    if(!quantity||bps>1000000)return ECONOMY_INVALID_ARGUMENT;
    uint64_t high=0,total=0;
    if(!multiply(base/10000,bps,high))return ECONOMY_OVERFLOW;
    const uint64_t low=(base%10000)*uint64_t(bps)/10000;
    if(low>max_amount-high||!multiply(high+low,quantity,total))return ECONOMY_OVERFLOW;
    out={high+low,total};return ECONOMY_OK;
}
Error EconomyManager::register_currency(std::string id){
    if(!valid_identifier(id))return ECONOMY_INVALID_ARGUMENT;
    return currencies_.insert(std::move(id)).second?ECONOMY_OK:ECONOMY_DUPLICATE;
}
Error EconomyManager::register_market(MarketDefinition m){
    if(!valid_market(m))return ECONOMY_INVALID_ARGUMENT;
    if(!currencies_.contains(m.currency_id))return ECONOMY_UNKNOWN_CURRENCY;
    auto id=m.id;return markets_.emplace(std::move(id),std::move(m)).second?ECONOMY_OK:ECONOMY_DUPLICATE;
}
Error EconomyManager::replace_market(MarketDefinition market){
    auto it=markets_.find(market.id);
    if(it==markets_.end()||!valid_market(market)||it->second.currency_id!=market.currency_id)return ECONOMY_INVALID_ARGUMENT;
    it->second=std::move(market);return ECONOMY_OK;
}
Result<uint64_t> EconomyManager::create_wallet(std::string_view currency){
    if(!currencies_.contains(std::string(currency)))return {ECONOMY_UNKNOWN_CURRENCY};
    if(!next_wallet_)return {ECONOMY_OVERFLOW};
    const auto id=next_wallet_;wallets_.emplace(id,Wallet{std::string(currency),0});++next_wallet_;return {ECONOMY_OK,id};
}
Error EconomyManager::destroy_wallet(uint64_t id){
    auto i=wallets_.find(id);if(i==wallets_.end())return ECONOMY_INVALID_WALLET;
    if(i->second.balance)return ECONOMY_NOT_EMPTY;
    wallets_.erase(i);return ECONOMY_OK;
}
Result<uint64_t> EconomyManager::balance(uint64_t id)const{
    auto i=wallets_.find(id);return i==wallets_.end()?Result<uint64_t>{ECONOMY_INVALID_WALLET}:Result<uint64_t>{ECONOMY_OK,i->second.balance};
}
Error EconomyManager::execute(Record r,const std::function<bool()>& deliver){
    if(!r.request_id||!r.amount_minor||(!r.from_wallet&&!r.to_wallet)||(r.from_wallet&&r.from_wallet==r.to_wallet))return ECONOMY_INVALID_ARGUMENT;
    // 已提交请求在钱包销毁后仍可幂等重放；比较实际操作参数，不重新扣款。
    if(auto i=requests_.find(r.request_id);i!=requests_.end()){
        const auto& old=ledger_[i->second];
        if(!r.currency_id[0])std::copy_n(old.currency_id,64,r.currency_id);
        return std::memcmp(&old,&r,sizeof(r))==0?ECONOMY_OK:ECONOMY_REQUEST_CONFLICT;
    }
    auto from=wallets_.find(r.from_wallet),to=wallets_.find(r.to_wallet);
    if((r.from_wallet&&from==wallets_.end())||(r.to_wallet&&to==wallets_.end()))return ECONOMY_INVALID_WALLET;
    const auto& currency=from!=wallets_.end()?from->second.currency:to->second.currency;
    if((to!=wallets_.end()&&currency!=to->second.currency)||(r.currency_id[0]&&currency!=r.currency_id))return ECONOMY_UNKNOWN_CURRENCY;
    copy_id(r.currency_id,currency);
    if(from!=wallets_.end()&&from->second.balance<r.amount_minor)return ECONOMY_INSUFFICIENT_FUNDS;
    if(to!=wallets_.end()&&r.amount_minor>max_amount-to->second.balance)return ECONOMY_OVERFLOW;
    // 先准备流水空间及幂等索引。交割回调失败，撤销索引；没有外部可见的部分提交。
    if(ledger_.size()==ledger_.capacity()){
        auto cap=ledger_.capacity();
        if(cap>=ledger_.max_size())return ECONOMY_OVERFLOW;
        ledger_.reserve(cap?cap+std::min(cap,ledger_.max_size()-cap):16);
    }
    requests_.emplace(r.request_id,ledger_.size());
    try{if(deliver&&!deliver()){requests_.erase(r.request_id);return ECONOMY_DELIVERY_REJECTED;}}
    catch(...){requests_.erase(r.request_id);throw;}
    if(from!=wallets_.end())from->second.balance-=r.amount_minor;
    if(to!=wallets_.end())to->second.balance+=r.amount_minor;
    ledger_.push_back(r);return ECONOMY_OK;
}
Error EconomyManager::deposit(uint64_t request,uint64_t wallet,uint64_t amount){if(!wallet)return ECONOMY_INVALID_WALLET;Record r{};r.request_id=request;r.to_wallet=wallet;r.amount_minor=amount;r.operation=ECONOMY_DEPOSIT;return execute(r);}
Error EconomyManager::withdraw(uint64_t request,uint64_t wallet,uint64_t amount){if(!wallet)return ECONOMY_INVALID_WALLET;Record r{};r.request_id=request;r.from_wallet=wallet;r.amount_minor=amount;r.operation=ECONOMY_WITHDRAW;return execute(r);}
Error EconomyManager::transfer(uint64_t request,uint64_t from,uint64_t to,uint64_t amount){if(!from||!to)return ECONOMY_INVALID_WALLET;Record r{};r.request_id=request;r.from_wallet=from;r.to_wallet=to;r.amount_minor=amount;r.operation=ECONOMY_TRANSFER;return execute(r);}
Result<Price> EconomyManager::quote(std::string_view market,std::string_view item,uint32_t operation,uint32_t quantity)const{
    if(operation!=ECONOMY_BUY&&operation!=ECONOMY_SELL)return {ECONOMY_INVALID_ARGUMENT};
    auto m=markets_.find(std::string(market));if(m==markets_.end())return {ECONOMY_UNKNOWN_MARKET};
    auto q=std::find_if(m->second.quotes.begin(),m->second.quotes.end(),[&](const auto& x){return x.item_definition_id==item;});
    if(q==m->second.quotes.end())return {ECONOMY_UNKNOWN_PRODUCT};
    Price p{};auto e=calculate_price(operation==ECONOMY_BUY?q->buy_price_minor:q->sell_price_minor,10000,quantity,p);
    return {e,p};
}
Error EconomyManager::settle(uint64_t request,std::string_view market,std::string_view item,
    uint32_t operation,uint32_t quantity,uint64_t player,uint64_t merchant,uint64_t player_ref,
    uint64_t merchant_ref,const std::function<bool(const Record&)>& deliver){
    if(!player||!merchant||player==merchant||!player_ref||!merchant_ref||player_ref==merchant_ref||
       !deliver||!valid_identifier(market)||!valid_identifier(item))return ECONOMY_INVALID_ARGUMENT;
    const bool buy=operation==ECONOMY_BUY;
    Record r{};
    r.request_id=request;r.from_wallet=buy?player:merchant;r.to_wallet=buy?merchant:player;
    r.source_ref=buy?merchant_ref:player_ref;r.target_ref=buy?player_ref:merchant_ref;
    r.operation=operation;r.quantity=quantity;
    copy_id(r.item_definition_id,item);copy_id(r.market_id,market);
    // 重试按原成交价核对请求，报价热更新不触发重复交付。
    if(auto it=requests_.find(request);it!=requests_.end()){
        r.amount_minor=ledger_[it->second].amount_minor;
        return execute(r);
    }
    auto price=quote(market,item,operation,quantity);
    if(!price)return price.error;
    r.amount_minor=price.value.total_price_minor;
    copy_id(r.currency_id,markets_.at(std::string(market)).currency_id);
    return execute(r,[&]{return deliver(r);});
}
bool EconomyManager::restore(Snapshot snapshot,Error* error){
    const auto finish=[error](Error code){
        if(error)*error=code;
        return code==ECONOMY_OK;
    };
    if(!wallets_.empty()||!ledger_.empty()||next_wallet_!=1)return finish(ECONOMY_INVALID_ARGUMENT);
    // 只重放账务，不触发外部交付。历史已注销钱包必须在末尾归零。
    EconomyManager replay;
    const auto valid_id=[&](uint64_t id){return id&&(!snapshot.next_wallet||id<snapshot.next_wallet);};
    for(const auto& [id,w]:snapshot.wallets){
        if(!valid_id(id)||!currencies_.contains(w.currency))return finish(ECONOMY_INVALID_ARGUMENT);
        replay.wallets_.emplace(id,Wallet{w.currency});
    }
    const auto canonical=[](const char (&key)[64]){
        const auto end=std::find(key,key+64,'\0');
        return end!=key+64&&std::all_of(end,key+64,[](char ch){return ch==0;});
    };
    for(const auto& r:snapshot.ledger){
        if(!canonical(r.market_id)||!canonical(r.item_definition_id)||!canonical(r.currency_id)||
           !currencies_.contains(r.currency_id)||replay.requests_.contains(r.request_id))
            return finish(ECONOMY_INVALID_ARGUMENT);
        const bool sale=r.operation==ECONOMY_BUY||r.operation==ECONOMY_SELL;
        if(sale){
            auto it=markets_.find(r.market_id);
            if(!r.quantity||r.amount_minor%r.quantity||!r.source_ref||!r.target_ref||r.source_ref==r.target_ref||
               !valid_identifier(r.item_definition_id)||it==markets_.end()||it->second.currency_id!=r.currency_id)
                return finish(ECONOMY_INVALID_ARGUMENT);
        }else if(r.operation<ECONOMY_DEPOSIT||r.operation>ECONOMY_TRANSFER||r.quantity||
                 r.source_ref||r.target_ref||r.market_id[0]||r.item_definition_id[0])return finish(ECONOMY_INVALID_ARGUMENT);
        if((r.operation==ECONOMY_DEPOSIT)!=(r.from_wallet==0)||
           (r.operation==ECONOMY_WITHDRAW)!=(r.to_wallet==0))return finish(ECONOMY_INVALID_ARGUMENT);
        for(auto id:{r.from_wallet,r.to_wallet})if(id){
            if(!valid_id(id))return finish(ECONOMY_INVALID_ARGUMENT);
            replay.wallets_.try_emplace(id,Wallet{r.currency_id});
        }
        if(replay.execute(r)!=ECONOMY_OK)return finish(ECONOMY_INVALID_ARGUMENT);
    }
    for(const auto& [id,w]:replay.wallets_){
        auto it=snapshot.wallets.find(id);
        if(w.balance!=(it==snapshot.wallets.end()?0:it->second.balance))return finish(ECONOMY_INVALID_ARGUMENT);
    }
    wallets_.swap(snapshot.wallets);
    ledger_.swap(replay.ledger_);
    requests_.swap(replay.requests_);
    next_wallet_=snapshot.next_wallet;
    return finish(ECONOMY_OK);
}
Error EconomyManager::get_ledger(uint64_t offset,std::span<Record> out,uint32_t& written)const noexcept{
    if(offset>ledger_.size()||out.size()>UINT32_MAX)return ECONOMY_INVALID_ARGUMENT;
    const auto count=std::min(out.size(),ledger_.size()-static_cast<std::size_t>(offset));
    if(count)std::copy_n(ledger_.begin()+static_cast<std::size_t>(offset),count,out.begin());
    written=static_cast<uint32_t>(count);return ECONOMY_OK;
}
}
