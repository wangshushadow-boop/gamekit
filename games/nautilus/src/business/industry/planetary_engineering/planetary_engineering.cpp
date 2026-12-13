#include "nautilus/business/industry/planetary_engineering.hpp"
#include "nautilus/business/industry/supply_networks.hpp"
#include "gamekit/movement/trajectory.hpp"
#include <algorithm>
#include <array>
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::industry::planetary_engineering {
namespace {
using Kind=Relocation::Kind;

// 先取无符号差，星图两端的有符号坐标相减可能溢出。
uint64_t gap(int64_t a,int64_t b){
    return a>b?uint64_t(a)-uint64_t(b):uint64_t(b)-uint64_t(a);
}

int64_t energy(PlanetPlacement a,PlanetPlacement b){
    // 三轴联动，最长轴每一千个星图单位消耗一份能源，不足一份向上取整。
    const auto distance=std::max({gap(a.x,b.x),gap(a.y,b.y),gap(a.z,b.z)});
    return int64_t(distance/1000+(distance%1000!=0));
}

gamekit::movement::Vec3 relative(PlanetPlacement origin,PlanetPlacement at){
    auto delta=[](int64_t a,int64_t b){return a>b?-double(gap(a,b)):double(gap(a,b));};
    return {delta(origin.x,at.x),delta(origin.y,at.y),delta(origin.z,at.z)};
}

bool valid_manifest(const ProjectView& p){
    const auto& r=p.request;
    std::set<std::pair<Kind,uint64_t>> seen;
    for(const auto& a:p.relocations){
        if(!r.target||a.kind>Kind::route||!a.id||a.from!=r.target||a.to!=r.planet||
           (a.kind==Kind::home&&a.id!=r.owner)||!seen.emplace(a.kind,a.id).second)return false;
    }
    return true;
}

bool current(const WorldDirectory& directory,const ProjectView& p){
    const auto& r=p.request;
    auto matches=[&](uint64_t planet,PlanetPlacement at){
        const auto body=directory.lookup_destination(at.universe_id,planet,0);
        return body&&body->owner_id==r.owner&&!body->public_access&&body->placement==at;
    };
    return matches(r.planet,p.origin)&&(!r.target||matches(r.target,r.destination));
}

bool authorized(const WorldDirectory& directory,const community::property::Service& rights,
                const ProjectView& p,uint64_t now){
    if(directory.revision()!=p.directory_revision||!current(directory,p))return false;
    const auto& r=p.request;
    if(!r.target)return true;
    // 安全声明双向生效。星主在其他星球的声明也限制主动撞击。
    for(const auto& [planet,placement]:directory.placements())
        if(directory.owner(planet)==r.owner&&rights.protected_planet(planet,now))return false;

    // 目录中的家园与挂载逐项对账，其他资产由宿主重新收齐并比较清单。
    bool home=false;
    std::set<uint64_t> instances;
    for(const auto& asset:p.relocations){
        if(asset.kind==Kind::home)home=true;
        if(asset.kind==Kind::instance)instances.insert(asset.id);
    }
    if(home!=(directory.home(r.owner)==r.target))return false;
    for(const auto& [id,mount]:directory.mounts())
        if(mount.planet_id==r.target&&!instances.erase(id))return false;
    return instances.empty();
}
}

std::vector<Encounter> Service::encounters(const WorldDirectory& directory,const Request& r)const{
    const auto world=directory.lookup_destination(r.destination.universe_id,r.planet,0);
    if(!world||!world->placement)return {};
    const auto origin=*world->placement;
    // 以起点为参考系，把整段匀速航程归一化为一秒。相遇进度与各期获得的能源无关。
    using namespace gamekit::movement;
    const TrajectorySegment segment[]={{1,{}}};
    const Trajectory path{{},relative(origin,r.destination),segment};
    std::vector<Encounter> hits;
    auto check=[&](uint64_t id,PlanetPlacement at){
        const auto hit=predict_encounter(path,{relative(origin,at),{},segment},0);
        if(hit&&hit->first_contact_s)hits.push_back({id,*hit->first_contact_s});
    };
    const auto& g=world->galaxy;
    check(0,{world->universe_id,g.x,g.y,g.z});
    for(const auto& [id,at]:directory.placements())
        if(id!=r.planet&&at.universe_id==world->universe_id)check(id,at);
    std::ranges::stable_sort(hits,{},&Encounter::progress);
    return hits;
}

bool Service::clear_path(const WorldDirectory& directory,const Request& r)const{
    const auto hits=encounters(directory,r);
    return r.target?(hits.size()==1&&hits.front().planet==r.target):hits.empty();
}

std::optional<ProjectView> Service::preview(const WorldDirectory& directory,const community::property::Service& rights,
        Request r,uint64_t now,const std::vector<Relocation>& relocations)const{
    const auto world=directory.lookup_destination(r.destination.universe_id,r.planet,0);
    if(!world||!world->placement||!r.owner||!r.engine||next_id_>=UINT64_MAX-1||
       references_planet(r.planet)||references_planet(r.target)||references_engine(r.engine))return {};
    ProjectView p;
    p.id=next_id_;
    p.directory_revision=directory.revision();
    p.request=r;
    p.origin=*world->placement;
    p.energy=energy(p.origin,r.destination);
    p.relocations=relocations;
    if(!p.energy||!valid_manifest(p)||!authorized(directory,rights,p,now)||!clear_path(directory,r))return {};
    return p;
}

std::optional<ProjectView> Service::start(const WorldDirectory& directory,const community::property::Service& rights,
        Request r,uint64_t now,const std::vector<Relocation>& relocations){
    auto p=preview(directory,rights,r,now,relocations);
    if(p){
        projects_.emplace(p->id,*p);
        ++next_id_;
    }
    return p;
}

std::optional<ProjectView> Service::view(uint64_t id)const{
    const auto it=projects_.find(id);
    if(it==projects_.end())return {};
    return it->second;
}

std::optional<ProjectView> Service::active(uint64_t planet)const{
    for(const auto& [id,p]:projects_)
        if(!p.complete&&p.request.planet==planet)return p;
    return {};
}

bool Service::pause(uint64_t id,uint64_t owner,bool paused){
    auto it=projects_.find(id);
    if(it==projects_.end()||it->second.complete||it->second.request.owner!=owner)return false;
    it->second.paused=paused;
    return true;
}

bool Service::cancel(uint64_t id,uint64_t owner){
    auto it=projects_.find(id);
    if(it==projects_.end()||it->second.complete||it->second.request.owner!=owner)return false;
    projects_.erase(it);
    return true;
}

std::optional<ProjectView> Service::advance(uint64_t id,const WorldDirectory& directory,
        const community::property::Service& rights,const supply_networks::Service& grid,
        uint64_t now,const std::vector<Relocation>& relocations){
    auto it=projects_.find(id);
    if(it==projects_.end())return {};
    auto& p=it->second;
    if(p.paused||p.complete||p.relocations!=relocations||!authorized(directory,rights,p,now))return {};
    const auto power=grid.view(p.request.engine);
    if(!power||power->period<=p.period||power->available.energy<=0||!clear_path(directory,p.request))return {};
    p.period=power->period;
    p.spent+=std::min(power->available.energy,p.energy-p.spent);
    p.complete=p.spent==p.energy;
    return p;
}

bool Service::references_planet(uint64_t planet)const{
    for(const auto& [id,p]:projects_)
        if(!p.complete&&planet&&(p.request.planet==planet||p.request.target==planet))return true;
    return false;
}

bool Service::references_engine(uint64_t engine)const{
    for(const auto& [id,p]:projects_)if(!p.complete&&p.request.engine==engine)return true;
    return false;
}

bool Service::valid_for(const WorldDirectory& directory,const std::function<bool(const Request&)>& valid_engine)const{
    for(const auto& [id,p]:projects_){
        if(p.directory_revision>directory.revision())return false;
        if(p.complete)continue;
        if(!current(directory,p)||(valid_engine&&!valid_engine(p.request)))return false;
        if(p.directory_revision==directory.revision()&&!clear_path(directory,p.request))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node out,rows(YAML::NodeType::Sequence);
    out["next_id"]=next_id_;
    for(const auto& [id,p]:projects_){
        YAML::Node row,assets(YAML::NodeType::Sequence);
        row["id"]=id;
        row["directory_revision"]=p.directory_revision;
        row["period"]=p.period;
        row["spent"]=p.spent;
        row["paused"]=p.paused;
        const auto& r=p.request;
        row["owner"]=r.owner;
        row["planet"]=r.planet;
        row["engine"]=r.engine;
        row["target"]=r.target;
        row["universe"]=p.origin.universe_id;
        row["origin"]=std::vector<int64_t>{p.origin.x,p.origin.y,p.origin.z};
        row["destination"]=std::vector<int64_t>{r.destination.x,r.destination.y,r.destination.z};
        for(const auto& a:p.relocations){
            YAML::Node asset;
            asset["kind"]=uint32_t(a.kind);
            asset["id"]=a.id;
            asset["from"]=a.from;
            asset["to"]=a.to;
            asset["revision"]=a.revision;
            assets.push_back(asset);
        }
        row["relocations"]=assets;
        rows.push_back(row);
    }
    out["projects"]=rows;
    return out;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["projects"].IsSequence())return false;
        candidate.next_id_=snapshot["next_id"].as<uint64_t>();
        if(!candidate.next_id_||candidate.next_id_==UINT64_MAX)return false;
        for(const auto& row:snapshot["projects"]){
            if(!row.IsMap()||row.size()!=13||!row["relocations"].IsSequence())return false;
            ProjectView p;
            p.id=row["id"].as<uint64_t>();
            p.directory_revision=row["directory_revision"].as<uint64_t>();
            p.period=row["period"].as<uint64_t>();
            p.spent=row["spent"].as<int64_t>();
            p.paused=row["paused"].as<bool>();
            const auto universe=row["universe"].as<uint64_t>();
            auto point=[&](const YAML::Node& position){
                const auto v=position.as<std::array<int64_t,3>>();
                return PlanetPlacement{universe,v[0],v[1],v[2]};
            };
            p.origin=point(row["origin"]);
            auto& r=p.request;
            r={row["owner"].as<uint64_t>(),row["planet"].as<uint64_t>(),row["engine"].as<uint64_t>(),
               row["target"].as<uint64_t>(),point(row["destination"])};
            p.energy=energy(p.origin,r.destination);
            p.complete=p.spent==p.energy;
            if(!p.id||p.id>=candidate.next_id_||!p.directory_revision||p.directory_revision==UINT64_MAX||
               !universe||!r.owner||!r.planet||!r.engine||r.planet==r.target||!p.energy||
               p.spent<0||p.spent>p.energy||bool(p.period)!=bool(p.spent)||(p.complete&&p.paused))return false;
            if(!p.complete&&(candidate.references_engine(r.engine)||candidate.references_planet(r.planet)||
                            candidate.references_planet(r.target)))return false;
            for(const auto& a:row["relocations"]){
                if(!a.IsMap()||a.size()!=5)return false;
                p.relocations.push_back({Kind(a["kind"].as<uint32_t>()),a["id"].as<uint64_t>(),
                    a["from"].as<uint64_t>(),a["to"].as<uint64_t>(),a["revision"].as<uint64_t>()});
            }
            if(!valid_manifest(p)||!candidate.projects_.emplace(p.id,std::move(p)).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::industry::planetary_engineering
