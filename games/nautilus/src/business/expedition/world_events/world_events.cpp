#include "nautilus/business/expedition/world_events.hpp"
#include "nautilus/business/simulation/world_directory.hpp"
#include "gamekit/spawn/spawn.hpp"
#include <random>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::world_events {

Service::Round::Round(uint64_t id,uint64_t round,uint64_t universe,uint64_t planet,uint64_t start,
                      uint64_t duration,uint64_t minimum)
    :state{id,round,universe,planet,start,duration,start+4*duration,0,Outcome::ongoing,{},{}},
     minimum_credit(minimum),
     clock({id,{start,start+duration,start+2*duration,start+3*duration},state.ends_at}),
     ledger(id,round){}

void Service::Round::advance(uint64_t tick){
    if(state.outcome!=Outcome::ongoing)return;
    (void)clock.advance(tick);
    state.phase=static_cast<uint32_t>(clock.phase());
    if(clock.ended()){
        state.outcome=Outcome::timeout;
        closed_at=state.ends_at;
    }
}

bool Service::advance(uint64_t tick){
    if(tick<now_)return false;
    for(auto& [id,rounds]:events_)rounds.back().advance(tick);
    now_=tick;
    return true;
}

std::optional<EventView> Service::schedule(const WorldDirectory& world,const Plan& plan){
    const auto [id,universe,seed,delay,duration,minimum]=plan;
    if(!id||!minimum||!duration||delay>UINT64_MAX-now_||duration>(UINT64_MAX-now_-delay)/4)return {};
    const auto it=events_.find(id);
    if(it!=events_.end()&&it->second.back().state.outcome==Outcome::ongoing)return {};
    const uint64_t round=it==events_.end()?1:it->second.size()+1;

    // 同一颗星球只抽一次，开更多分线不提高中选概率。
    std::vector<gamekit::spawn::SpawnEntry> sites;
    for(const auto& [planet,position]:world.placements())
        if(position.universe_id==universe&&world.planets().at(planet).public_access&&world.has_surface(universe,planet))
            sites.push_back({planet,1});
    if(sites.empty())return {};
    gamekit::spawn::SpawnPool pool(1,std::move(sites),{{1,0}});
    std::seed_seq sequence{seed,seed>>32,id,id>>32,round,round>>32};
    std::mt19937_64 rng(sequence);
    const auto planet=pool.choose((rng()>>11)*0x1.0p-53).value();
    const auto start=now_+rng()%(delay+1);
    auto& run=events_[id].emplace_back(id,round,universe,planet,start,duration,minimum);
    run.advance(now_);
    return run.state;
}

const Service::Round* Service::find(uint64_t id,uint64_t round)const{
    const auto it=events_.find(id);
    return it!=events_.end()&&round&&round<=it->second.size()?&it->second[round-1]:nullptr;
}

Service::Round* Service::active(uint64_t id,uint64_t round){
    const auto it=events_.find(id);
    if(it==events_.end()||round!=it->second.size())return nullptr;
    auto& run=it->second.back();
    return run.state.phase?&run:nullptr;
}

std::optional<EventView> Service::view(uint64_t id,uint64_t round)const{
    if(const auto* run=find(id,round))return run->state;
    return {};
}

std::optional<EventView> Service::latest(uint64_t id)const{
    const auto it=events_.find(id);
    if(it==events_.end())return {};
    return it->second.back().state;
}

std::vector<EventView> Service::boss_tasks()const{
    std::vector<EventView> tasks;
    for(const auto& [id,rounds]:events_)
        if(rounds.back().state.phase)tasks.push_back(rounds.back().state);
    return tasks;
}

bool Service::Round::record(uint64_t fact_id,uint64_t participant,Kind kind,uint64_t value){
    if(kind<Kind::combat||kind>Kind::objective)return false;
    const auto it=state.credit.find(participant);
    if(it!=state.credit.end()&&value>UINT64_MAX-it->second)return false;
    const gamekit::objective::Contribution fact{state.event_id,state.round,participant,
                                              static_cast<uint64_t>(kind),fact_id,value};
    if(ledger.record(fact)!=gamekit::objective::ContributionResult::recorded)return false;
    state.credit[participant]+=value;
    return true;
}

bool Service::record_contribution(uint64_t id,uint64_t round,uint64_t fact_id,uint64_t participant,
                                  Kind kind,uint64_t value){
    auto* run=active(id,round);
    return run&&run->record(fact_id,participant,kind,value);
}

bool Service::finish(uint64_t id,uint64_t round,Outcome outcome){
    auto* run=active(id,round);
    if(!run||(outcome!=Outcome::defeated&&outcome!=Outcome::escaped))return false;
    run->state.outcome=outcome;
    run->state.phase=0;
    run->closed_at=now_;
    return true;
}

std::vector<uint64_t> Service::winners(uint64_t id,uint64_t round)const{
    std::vector<uint64_t> players;
    const auto* run=find(id,round);
    if(run&&run->state.outcome==Outcome::defeated)
        for(const auto& [player,total]:run->state.credit)
            if(total>=run->minimum_credit)players.push_back(player);
    return players;
}

uint64_t Service::Round::reward(uint64_t player)const{
    const auto it=state.credit.find(player);
    if(state.outcome!=Outcome::defeated||it==state.credit.end()||it->second<minimum_credit)return 0;
    return it->second;
}

bool Service::claim(uint64_t id,uint64_t round,uint64_t player,const std::function<bool(uint64_t)>& deliver){
    const auto* run=find(id,round);
    if(!run||!deliver)return false;
    const auto amount=run->reward(player);
    if(!amount)return false;
    // 资格属于玩家，换角色、换队和进入下一轮都不改变原轮次的领取结果。
    auto& claimed=events_.at(id)[round-1].state.claimed;
    if(!claimed.insert(player).second)return false;
    if(deliver(amount))return true;
    claimed.erase(player);
    return false;
}

bool Service::references(uint64_t player)const{
    for(const auto& [id,rounds]:events_)
        for(const auto& run:rounds)if(run.state.credit.contains(player))return true;
    return false;
}

bool Service::references_planet(uint64_t planet)const{
    for(const auto& [id,rounds]:events_)
        for(const auto& run:rounds)if(run.state.planet==planet)return true;
    return false;
}

bool Service::valid_for(const WorldDirectory& world)const{
    for(const auto& [id,rounds]:events_)for(const auto& run:rounds){
        const auto& s=run.state;
        const auto site=world.lookup_destination(s.universe,s.planet,0);
        if(!site||!site->public_access)return false;
        for(const auto& [player,total]:s.credit)if(!world.players().contains(player))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node root,rows(YAML::NodeType::Sequence);
    root["now"]=now_;
    for(const auto& [id,rounds]:events_)for(const auto& run:rounds){
        const auto& s=run.state;
        YAML::Node row,facts(YAML::NodeType::Sequence);
        row["event_id"]=id;
        row["round"]=s.round;
        row["universe"]=s.universe;
        row["planet"]=s.planet;
        row["starts_at"]=s.starts_at;
        row["phase_ticks"]=s.phase_ticks;
        row["minimum_credit"]=run.minimum_credit;
        row["outcome"]=static_cast<uint32_t>(s.outcome);
        row["closed_at"]=run.closed_at;
        row["claimed"]=std::vector<uint64_t>(s.claimed.begin(),s.claimed.end());
        for(const auto& fact:run.ledger.capture().facts)
            facts.push_back(std::vector<uint64_t>{fact.fact_id,fact.participant,fact.kind,fact.amount});
        row["facts"]=facts;
        rows.push_back(row);
    }
    root["rounds"]=rows;
    return root;
}

bool Service::restore(const YAML::Node& root){
    Service candidate;
    try{
        if(!root.IsMap()||root.size()!=2||!root["rounds"].IsSequence())return false;
        candidate.now_=root["now"].as<uint64_t>();
        for(const auto& row:root["rounds"]){
            if(!row.IsMap()||row.size()!=11||!row["facts"].IsSequence()||!row["claimed"].IsSequence())return false;
            const auto id=row["event_id"].as<uint64_t>(),round=row["round"].as<uint64_t>();
            const auto universe=row["universe"].as<uint64_t>(),planet=row["planet"].as<uint64_t>();
            const auto start=row["starts_at"].as<uint64_t>(),duration=row["phase_ticks"].as<uint64_t>();
            const auto minimum=row["minimum_credit"].as<uint64_t>(),closed=row["closed_at"].as<uint64_t>();
            const auto outcome=static_cast<Outcome>(row["outcome"].as<uint32_t>());
            auto& rounds=candidate.events_[id];
            if(!id||!universe||!planet||!minimum||!duration||duration>(UINT64_MAX-start)/4||
               round!=rounds.size()+1||closed>candidate.now_)return false;
            if(!rounds.empty()&&(rounds.back().state.outcome==Outcome::ongoing||rounds.back().closed_at>start))
                return false;

            // 固定已抽出的地点与排期，按终局刻度核对结果，贡献合计与获奖名单只从事实推导。
            auto& run=rounds.emplace_back(id,round,universe,planet,start,duration,minimum);
            const auto tick=outcome==Outcome::ongoing?candidate.now_:closed;
            run.advance(tick);
            if(outcome==Outcome::defeated||outcome==Outcome::escaped){
                if(!run.state.phase)return false;
                run.state.outcome=outcome;
                run.state.phase=0;
                run.closed_at=closed;
            }
            if(run.state.outcome!=outcome||run.closed_at!=closed)return false;
            for(const auto& fact:row["facts"]){
                if(tick<start||!fact.IsSequence()||fact.size()!=4||
                   !run.record(fact[0].as<uint64_t>(),fact[1].as<uint64_t>(),
                               static_cast<Kind>(fact[2].as<uint64_t>()),fact[3].as<uint64_t>()))return false;
            }
            for(const auto& value:row["claimed"]){
                const auto player=value.as<uint64_t>();
                if(!run.reward(player)||!run.state.claimed.insert(player).second)return false;
            }
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::expedition::world_events
