#include "nautilus/business/community/warfare.hpp"
#include <algorithm>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::community::warfare {
namespace {
using property::Action;
using industry::construction::BuildingView;

// 临时队优先，同号的队伍、公会和独行玩家属于不同阵营。
auto side(const Participant& p){
    return std::pair{p.party?2:p.guild?1:0,p.party?p.party:p.guild?p.guild:p.player};
}

bool fresh(const ContestView& v,uint64_t id){
    return id&&std::ranges::find(v.losses,id,&Fact::fact_id)==v.losses.end()&&
           std::ranges::find(v.rebuild,id,&Rebuild::fact_id)==v.rebuild.end();
}

bool authorized(const ContestView& v,Action action,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit,const law_enforcement::Service& law){
    const auto report=law.incident_view(v.response_id);
    if(!report||report->planet!=v.target.planet||report->incident!=v.target.round||
       report->owner!=v.owner||report->attacker!=v.attacker||report->principal!=v.principal||
       report->status>=law_enforcement::Status::closed||law.now()!=context.diplomacy.now())return false;
    const bool defend=action==Action::defend;
    const property::Request request{defend?v.owner:v.attacker,v.target.planet,action,defend?0:v.principal};
    return permit.request==request&&property.revalidate(context,permit);
}

bool add_damage(ContestView& v,Rebuild item){
    if(!v.response_id||!v.landed||!fresh(v,item.fact_id)||!item.building||!item.kind||!item.region_id||
       (item.replacement&&(!v.control||item.replacement<=item.building)))return false;
    for(const auto& other:v.rebuild)
        if(item.building==other.building||(item.region_id==other.region_id&&item.cell==other.cell)||
           (item.replacement&&item.replacement==other.replacement))return false;
    v.rebuild.push_back(item);
    return true;
}
} // namespace

bool Service::open(ContestView v,bool restoring){
    const auto [planet,post,round,instance]=v.target;
    if(!planet||!post||!round||!instance)return false;
    std::vector<uint64_t> players;
    for(const auto& p:v.participants){
        if(!restoring&&active_for(p.player))return false;
        players.push_back(p.player);
    }
    if(players.empty()||std::ranges::all_of(v.participants,[&](const auto& p){
        return side(p)==side(v.participants.front());
    }))return false;
    if(v.response_id){
        if(players.size()!=2||v.owner==v.attacker||v.owner==v.principal||responses_.contains(v.response_id)||
           std::ranges::find(players,v.owner)==players.end()||std::ranges::find(players,v.attacker)==players.end())
            return false;
    }else if(v.owner||v.attacker||v.principal||!v.landed)return false;
    // 分线只限定事实来源，不参与据点唯一键。时限尚未开放，控制保持到下一次易手。
    if(!controls_[planet].begin_contest(post,round,{1,UINT64_MAX},players))return false;
    if(v.response_id)responses_.insert(v.response_id);
    history_[{planet,post}].push_back(std::move(v));
    return true;
}

bool Service::begin(Target target,std::vector<Participant> players){
    ContestView v;
    v.target=target;
    v.participants=std::move(players);
    return open(std::move(v));
}

bool Service::begin_invasion(Target target,std::vector<Participant> players,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit,const law_enforcement::Service& law,
        uint64_t response_id,bool landed){
    const auto report=law.incident_view(response_id);
    if(!report)return false;
    ContestView v;
    v.target=target;
    v.participants=std::move(players);
    v.response_id=response_id;
    v.landed=landed;
    v.owner=report->owner;
    v.attacker=report->attacker;
    v.principal=report->principal;
    return authorized(v,Action::attack,property,context,permit,law)&&open(std::move(v));
}

bool Service::land(Target target,const std::vector<Participant>& players,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit,const law_enforcement::Service& law){
    auto* v=active(target);
    if(!v||v->landed||!std::ranges::is_permutation(v->participants,players)||
       !authorized(*v,Action::attack,property,context,permit,law))return false;
    v->landed=true;
    return true;
}

ContestView* Service::active(Target target){
    const auto it=history_.find({target.planet,target.post});
    if(it==history_.end())return nullptr;
    auto& v=it->second.back();
    return v.target==target&&!v.control?&v:nullptr;
}

bool Service::opposed(const ContestView& v,uint64_t player,uint64_t other){
    if(v.control||!v.landed)return false;
    const auto actor=std::ranges::find(v.participants,player,&Participant::player);
    const auto victim=std::ranges::find(v.participants,other,&Participant::player);
    return actor!=v.participants.end()&&victim!=v.participants.end()&&side(*actor)!=side(*victim)&&
        std::ranges::none_of(v.losses,[&](const Fact& f){return f.defeated==player||f.defeated==other;});
}

bool Service::record(ContestView& v,Fact fact){
    if(!fresh(v,fact.fact_id)||!opposed(v,fact.actor,fact.defeated))return false;
    // 仅剩一个阵营时提交一次夺点。参战者退场后不能继续击败别人。
    const bool won=std::ranges::none_of(v.participants,[&](const auto& p){
        return p.player!=fact.defeated&&opposed(v,fact.actor,p.player);
    });
    if(won){
        const auto actor=std::ranges::find(v.participants,fact.actor,&Participant::player);
        const auto [planet,post,round,instance]=v.target;
        if(controls_.at(planet).advance_contest(post,round,actor->player,1)!=gamekit::territory::ContestResult::captured)
            return false;
        v.winner=actor->player;
        v.control=diplomacy::ControlResult{planet,post,round,actor->party?0:actor->guild};
    }
    v.losses.push_back(fact);
    return true;
}

std::optional<ContestView> Service::advance_contest(Target target,Fact fact){
    auto* v=active(target);
    if(!v||v->response_id||!record(*v,fact))return {};
    return *v;
}

std::optional<ContestView> Service::advance_contest(Target target,Fact fact,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit,const law_enforcement::Service& law){
    auto* v=active(target);
    if(!v||!v->response_id||permit.request.actor!=fact.actor)return {};
    const auto action=fact.actor==v->owner?Action::defend:Action::damage;
    if(!authorized(*v,action,property,context,permit,law)||!record(*v,fact))return {};
    return *v;
}

bool Service::record_damage(Target target,uint64_t fact_id,const BuildingView& b,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit,const law_enforcement::Service& law){
    auto* v=active(target);
    if(!v||b.planet!=target.planet||b.owner!=v->owner||b.cells.empty()||
       !authorized(*v,Action::damage,property,context,permit,law))return false;
    return add_damage(*v,{fact_id,b.id,b.kind,b.region_id,b.cells.front()});
}

bool Service::confirm_rebuilt(Target target,const BuildingView& b,const property::Service& property,
        const property::Context& context,const property::AccessDecision& permit){
    const auto site=history_.find({target.planet,target.post});
    if(site==history_.end()||b.cells.empty()||b.planet!=target.planet||permit.request.actor!=b.owner||
       permit.request.planet!=target.planet||permit.request.action!=Action::build||!property.revalidate(context,permit))
        return false;
    for(auto& v:site->second){
        if(v.target!=target||!v.control||v.owner!=b.owner)continue;
        for(auto& item:v.rebuild){
            if(item.replacement||b.id<=item.building||b.kind!=item.kind||b.region_id!=item.region_id||
               b.cells.front()!=item.cell)continue;
            item.replacement=b.id;
            return true;
        }
    }
    return false;
}

std::optional<ContestView> Service::contest_view(uint64_t planet,uint64_t post)const{
    const auto it=history_.find({planet,post});
    if(it==history_.end())return {};
    return it->second.back();
}

std::optional<ContestView> Service::active_for(uint64_t player)const{
    for(const auto& [site,rounds]:history_){
        const auto& v=rounds.back();
        if(!v.control&&std::ranges::find(v.participants,player,&Participant::player)!=v.participants.end())return v;
    }
    return {};
}

bool Service::cancel_invasion(Target target){
    const auto* v=active(target);
    if(!v||!v->response_id||!v->losses.empty()||!v->rebuild.empty()||
       !controls_.at(target.planet).cancel_contest(target.post,target.round))return false;
    responses_.erase(v->response_id);
    auto it=history_.find({target.planet,target.post});
    it->second.pop_back();
    if(it->second.empty())history_.erase(it);
    return true;
}

std::vector<ContestView> Service::ongoing()const{
    std::vector<ContestView> result;
    for(const auto& [site,rounds]:history_)if(!rounds.back().control)result.push_back(rounds.back());
    return result;
}

std::vector<ContestView> Service::contests()const{
    std::vector<ContestView> result;
    for(const auto& [site,rounds]:history_)result.insert(result.end(),rounds.begin(),rounds.end());
    return result;
}

bool Service::references(uint64_t player)const{
    for(const auto& [site,rounds]:history_)for(const auto& v:rounds)
        if(player&&(v.principal==player||std::ranges::find(v.participants,player,&Participant::player)!=v.participants.end()))
            return true;
    return false;
}

bool Service::references_planet(uint64_t planet)const{
    const auto it=history_.lower_bound({planet,0});
    return it!=history_.end()&&it->first.first==planet;
}

YAML::Node Service::save()const{
    YAML::Node result,rows(YAML::NodeType::Sequence);
    for(const auto& [site,rounds]:history_)for(const auto& v:rounds){
        YAML::Node row;
        row["planet"]=v.target.planet;
        row["post"]=v.target.post;
        row["round"]=v.target.round;
        row["instance"]=v.target.instance;
        row["landed"]=v.landed;
        row["response_id"]=v.response_id;
        row["owner"]=v.owner;
        row["attacker"]=v.attacker;
        row["principal"]=v.principal;
        for(const auto& p:v.participants){
            YAML::Node entry;
            entry["player"]=p.player;
            entry["guild"]=p.guild;
            entry["party"]=p.party;
            row["participants"].push_back(entry);
        }
        YAML::Node losses(YAML::NodeType::Sequence),rebuild(YAML::NodeType::Sequence);
        for(const auto& f:v.losses){
            YAML::Node entry;
            entry["fact_id"]=f.fact_id;
            entry["actor"]=f.actor;
            entry["defeated"]=f.defeated;
            losses.push_back(entry);
        }
        for(const auto& r:v.rebuild){
            YAML::Node entry;
            entry["fact_id"]=r.fact_id;
            entry["building"]=r.building;
            entry["kind"]=r.kind;
            entry["region_id"]=r.region_id;
            entry["cell"]=r.cell;
            entry["replacement"]=r.replacement;
            rebuild.push_back(entry);
        }
        row["losses"]=losses;
        row["rebuild"]=rebuild;
        rows.push_back(row);
    }
    result["contests"]=rows;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=1||!snapshot["contests"].IsSequence())return false;
        std::set<uint64_t> active_players;
        for(const auto& row:snapshot["contests"]){
            if(!row.IsMap()||row.size()!=12||!row["participants"].IsSequence()||
               !row["losses"].IsSequence()||!row["rebuild"].IsSequence())return false;
            const Target target{row["planet"].as<uint64_t>(),row["post"].as<uint64_t>(),
                                row["round"].as<uint64_t>(),row["instance"].as<uint64_t>()};
            ContestView v;
            v.target=target;
            v.landed=row["landed"].as<bool>();
            v.response_id=row["response_id"].as<uint64_t>();
            v.owner=row["owner"].as<uint64_t>();
            v.attacker=row["attacker"].as<uint64_t>();
            v.principal=row["principal"].as<uint64_t>();
            for(const auto& p:row["participants"]){
                if(!p.IsMap()||p.size()!=3)return false;
                v.participants.push_back({p["player"].as<uint64_t>(),p["guild"].as<uint64_t>(),p["party"].as<uint64_t>()});
            }
            // 按原顺序复算胜方，重放同一战果或终局后的额外击败都会使整份存档无效。
            if(!candidate.open(std::move(v),true))return false;
            auto& current=candidate.history_.at({target.planet,target.post}).back();
            for(const auto& f:row["losses"]){
                if(!f.IsMap()||f.size()!=3||!candidate.record(current,{f["fact_id"].as<uint64_t>(),
                    f["actor"].as<uint64_t>(),f["defeated"].as<uint64_t>()}))return false;
            }
            // 存档按据点而非时间排序，必须等每轮战果复算后再校验未结束战局之间的冲突。
            if(!current.control)for(const auto& p:current.participants)
                if(!active_players.insert(p.player).second)return false;
            for(const auto& r:row["rebuild"]){
                if(!r.IsMap()||r.size()!=6||!add_damage(current,{r["fact_id"].as<uint64_t>(),
                    r["building"].as<uint64_t>(),r["kind"].as<uint32_t>(),r["region_id"].as<uint32_t>(),
                    r["cell"].as<uint32_t>(),r["replacement"].as<uint64_t>()}))return false;
            }
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::community::warfare
