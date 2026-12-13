#include "nautilus/business/civilization/city_services.hpp"
#include "gamekit/objective/objective.hpp"
#include <algorithm>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::city_services {
namespace {
using simulation::scene_travel::SceneView;
using gamekit::reservation::ReservationPool;

bool present(const InstanceBinding& who,SceneView scene,const Venue& venue){
    return who.session&&who.generation&&who.player_id&&who.character_id&&scene.capacity&&!scene.busy&&
        scene.address==venue.address&&who.address==scene.address;
}

payments::Quote quote(uint64_t participant,Request r){
    return {participant,0,r.fee,r.rules_revision,r.venue,payments::Purpose::city};
}

bool matches_ledger(const payments::Service& ledger,uint64_t participant,Request r){
    const auto receipt=ledger.receipt(r.session);
    if(!r.fee)return !receipt||receipt->quote.purpose!=payments::Purpose::city;
    const auto view=ledger.payment_view(r.session,0);
    return receipt&&receipt->operation==payments::Operation::payment&&receipt->quote==quote(participant,r)&&
        view&&!view->refunded&&view->delivered==r.fee;
}
}

bool Service::publish(Venue v){
    if(!v.id||!v.address.universe_id||!v.address.instance_id||!v.rules_revision||
       v.kind<Kind::port||v.kind>Kind::exhibition)return false;
    auto it=venues_.find(v.id);
    if(it==venues_.end()){
        venues_.emplace(v.id,Facility{v,ReservationPool(v.id,1)});
        return true;
    }
    auto& old=it->second.venue;
    if(old.kind!=v.kind||old.address!=v.address||old.rules_revision>=v.rules_revision)return false;
    old=v;
    return true;
}

std::optional<ServiceView> Service::view(uint64_t venue,uint64_t participant,uint64_t session)const{
    const auto it=venues_.find(venue);
    if(it==venues_.end()||!participant)return {};
    ServiceView out{it->second.venue,{},{},"每次入场收取公示费用，同一局只结算一次。"};
    if(session){
        const auto found=sessions_.find(session);
        if(found==sessions_.end()||found->second.request.venue!=venue||found->second.participant!=participant)return {};
        out.session=found->second.request;
        out.result=found->second.result;
    }
    if(out.venue.kind==Kind::casino){
        out.rules="每局按公示费用掷一次六面骰，收集不同点数，仅记分，无金币奖励。";
        gamekit::objective::Discovery faces(0x3f);
        for(const auto& [id,s]:sessions_)
            if(s.participant==participant&&s.request.venue==venue)faces.discover(1ull<<(s.result-1));
        out.distinct_faces=faces.current();
    }
    return out;
}

std::vector<ServiceView> Service::venues(const InstanceBinding& who)const{
    std::vector<ServiceView> out;
    if(!who.character_id)return out;
    // 局号取宿主递增的交易号。每处只附带本人的最近一次结算，包含已闭馆的旧局。
    std::map<uint64_t,uint64_t> latest;
    for(const auto& [id,session]:sessions_)
        if(session.participant==who.character_id)latest[session.request.venue]=id;
    for(const auto& [id,facility]:venues_)
        if(facility.venue.address==who.address)out.push_back(*view(id,who.character_id,latest[id]));
    return out;
}

bool Service::reserve(const InstanceBinding& who,SceneView scene,uint64_t venue,uint64_t now,uint64_t duration){
    auto it=venues_.find(venue);
    if(it==venues_.end()||!it->second.venue.open||!present(who,scene,it->second.venue))return false;
    auto pool=it->second.pool;
    if(!pool.advance(now)||!pool.acquire(who.character_id,duration))return false;
    it->second.pool=std::move(pool);
    return true;
}

std::optional<ServicePlan> Service::plan_service(const InstanceBinding& who,SceneView scene,Request r,
        uint64_t now,uint64_t sample,payments::Service& ledger,uint64_t gold){
    auto it=venues_.find(r.venue);
    if(!r.session||it==venues_.end()||!present(who,scene,it->second.venue))return {};
    const auto participant=who.character_id;
    // 旧局先验证原请求和原流水，重连不受当前定价、开闭或新预约影响。
    if(auto found=sessions_.find(r.session);found!=sessions_.end()){
        const auto& s=found->second;
        if(s.participant!=participant||s.request!=r||!matches_ledger(ledger,participant,r))return {};
        ServicePlan replay{s.result,true,{}};
        if(r.fee){
            replay.payment=ledger.receipt(r.session);
            replay.payment->replayed=true;
        }
        return replay;
    }
    const auto& v=it->second.venue;
    if(!v.open||v.fee!=r.fee||v.rules_revision!=r.rules_revision)return {};
    auto pool=it->second.pool;
    if(!pool.advance(now))return {};
    if(!pool.available()){
        const auto held=pool.capture();
        if(!pool.release({r.venue,participant,held.last_serial}))return {};
    }
    ServicePlan plan{v.kind==Kind::casino?sample%6+1:0,false,{}};
    if(r.fee){
        if(ledger.receipt(r.session))return {};
        const auto current=quote(participant,r);
        plan.payment=ledger.plan_payment(r.session,current,current,gold);
        if(!plan.payment)return {};
    }else if(!matches_ledger(ledger,participant,r))return {};
    it->second.pool=std::move(pool);
    sessions_.emplace(r.session,Session{r,participant,plan.result});
    return plan;
}

bool Service::references(uint64_t character)const{
    for(const auto& [id,f]:venues_)if(f.pool.capture().active.contains(character))return true;
    return std::ranges::any_of(sessions_,[&](const auto& entry){return entry.second.participant==character;});
}

bool Service::references_instance(uint64_t instance)const{
    return std::ranges::any_of(venues_,[&](const auto& entry){
        return entry.second.venue.address.instance_id==instance;
    });
}

bool Service::valid_for(const payments::Service& ledger,const std::function<bool(uint64_t)>& valid_character,
                        const std::function<bool(InstanceAddress)>& valid_interior)const{
    for(const auto& [id,f]:venues_){
        if(!valid_interior(f.venue.address))return false;
        const auto held=f.pool.capture();
        if(!held.active.empty()&&!valid_character(held.active.begin()->first))return false;
    }
    for(const auto& [id,s]:sessions_)
        if(!valid_character(s.participant)||!matches_ledger(ledger,s.participant,s.request))return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node out,venues(YAML::NodeType::Sequence),sessions(YAML::NodeType::Sequence);
    for(const auto& [id,f]:venues_){
        const auto& v=f.venue;
        const auto held=f.pool.capture();
        YAML::Node row;
        row["id"]=id;
        row["kind"]=static_cast<unsigned>(v.kind);
        row["universe"]=v.address.universe_id;
        row["instance"]=v.address.instance_id;
        row["fee"]=v.fee;
        row["rules_revision"]=v.rules_revision;
        row["open"]=v.open;
        row["now"]=held.now;
        row["last_serial"]=held.last_serial;
        row["holder"]=held.active.empty()?0:held.active.begin()->first;
        row["expires_at"]=held.active.empty()?0:held.active.begin()->second.expires_at;
        venues.push_back(row);
    }
    for(const auto& [id,s]:sessions_){
        YAML::Node row;
        row["session"]=id;
        row["venue"]=s.request.venue;
        row["participant"]=s.participant;
        row["fee"]=s.request.fee;
        row["rules_revision"]=s.request.rules_revision;
        row["result"]=s.result;
        sessions.push_back(row);
    }
    out["venues"]=venues;
    out["sessions"]=sessions;
    return out;
}

bool Service::restore(const YAML::Node& state){
    Service candidate;
    try{
        if(!state.IsMap()||state.size()!=2||!state["venues"].IsSequence()||!state["sessions"].IsSequence())return false;
        for(const auto& row:state["venues"]){
            if(!row.IsMap()||row.size()!=11)return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            if(value("kind")>static_cast<unsigned>(Kind::exhibition))return false;
            const Venue v{value("id"),static_cast<Kind>(value("kind")),{value("universe"),value("instance")},
                          value("fee"),value("rules_revision"),row["open"].as<bool>()};
            if(candidate.venues_.contains(v.id)||!candidate.publish(v))return false;
            auto& pool=candidate.venues_.at(v.id).pool;
            auto held=pool.capture();
            held.now=value("now");
            held.last_serial=value("last_serial");
            const auto holder=value("holder"),expires=value("expires_at");
            if(holder)held.active[holder]={held.last_serial,expires};
            else if(expires)return false;
            if(!pool.restore(std::move(held)))return false;
        }
        for(const auto& row:state["sessions"]){
            if(!row.IsMap()||row.size()!=6)return false;
            const auto value=[&](const char* key){return row[key].as<uint64_t>();};
            const Request r{value("venue"),value("session"),value("fee"),value("rules_revision")};
            const auto participant=value("participant"),result=value("result");
            if(!participant||!r.session||!r.rules_revision||!candidate.venues_.contains(r.venue))return false;
            const auto& v=candidate.venues_.at(r.venue).venue;
            if(r.rules_revision>v.rules_revision||(r.rules_revision==v.rules_revision&&(!v.open||r.fee!=v.fee))||
               (v.kind==Kind::casino?(!result||result>6):result!=0))return false;
            if(!candidate.sessions_.emplace(r.session,Session{r,participant,result}).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::city_services
