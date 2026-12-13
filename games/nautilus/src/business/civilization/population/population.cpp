#include "nautilus/business/civilization/population.hpp"
#include "gamekit/reservation/reservation.hpp"
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::population {
namespace {
using Buildings=industry::construction::Service;

bool housing(const industry::construction::BuildingView& home,const HomeCatalog& catalog){
    const auto* definition=catalog.building(home.kind);
    return definition&&definition->housing;
}

bool workplace(uint64_t home,uint64_t facility,const Buildings& buildings,const HomeCatalog& catalog){
    const auto source=buildings.view(home),target=buildings.view(facility);
    if(!source||!target||source->planet!=target->planet||source->region_id!=target->region_id)return false;
    const auto* definition=catalog.building(target->kind);
    return definition&&definition->capability()!=FacilityCapability::none;
}

bool fill_job(gamekit::population::Population& population,uint64_t facility){
    return population.apply_config({facility,1})&&population.assign(facility,1);
}
}

bool Service::move_in(uint64_t resident,uint64_t home,const Buildings& buildings,const HomeCatalog& catalog){
    const auto building=buildings.view(home);
    if(!resident||!building||!housing(*building,catalog))return false;
    for(const auto& [planet,town]:settlements_)if(town.homes.contains(resident))return false;
    auto& town=settlements_[building->planet];
    const auto beds=std::ranges::count_if(town.homes,[&](const auto& entry){return entry.second==home;});
    if(static_cast<size_t>(beds)>=building->cells.size()||!town.population.move_in(1))return false;
    town.homes.emplace(resident,home);
    return true;
}

bool Service::move_out(uint64_t resident){
    for(auto& [planet,town]:settlements_){
        if(!town.homes.contains(resident))continue;
        if(town.jobs.contains(resident)||!town.population.move_out(1))return false;
        town.homes.erase(resident);
        return true;
    }
    return false;
}

bool Service::advance_settlement(uint64_t planet,uint64_t period,const std::vector<Assignment>& jobs,
        uint64_t supplied_residents,bool habitable,const Buildings& buildings,const HomeCatalog& catalog){
    const auto it=settlements_.find(planet);
    if(it==settlements_.end()||period<=it->second.period||period==UINT64_MAX)return false;
    auto& town=it->second;
    const auto stats=town.population.stats();
    gamekit::population::Population next;
    if(!next.restore({stats.arrivals,stats.departures,{}}))return false;
    std::map<uint64_t,uint64_t> assignments;
    if(!jobs.empty()){
        if(!supplied_residents||!habitable)return false;
        // 供给名额按居民预约，岗位名额按设施分配。两项均成功才能发布新班次。
        gamekit::reservation::ReservationPool slots(planet,static_cast<uint32_t>(std::min<uint64_t>(supplied_residents,UINT32_MAX)));
        if(!slots.advance(period))return false;
        for(const auto& [resident,facility]:jobs){
            const auto home=town.homes.find(resident);
            const auto last=last_work_.find(resident);
            if(home==town.homes.end()||(last!=last_work_.end()&&last->second>=period)||
               !workplace(home->second,facility,buildings,catalog)||!slots.acquire(resident,1)||
               !fill_job(next,facility))return false;
            assignments.emplace(resident,facility);
        }
    }
    town.period=period;
    town.population=std::move(next);
    town.jobs=std::move(assignments);
    for(const auto& job:jobs)last_work_[job.resident]=period;
    return true;
}

std::optional<WorkforceView> Service::view(uint64_t planet)const{
    const auto it=settlements_.find(planet);
    if(it==settlements_.end())return {};
    const auto& town=it->second;
    WorkforceView result{planet,town.period,town.population.stats(),town.homes,{}};
    for(const auto& [resident,facility]:town.jobs)result.assignments.push_back({resident,facility});
    return result;
}

std::optional<Assignment> Service::assignment(uint64_t resident,uint64_t period)const{
    for(const auto& [planet,town]:settlements_){
        if(town.period!=period)continue;
        if(auto it=town.jobs.find(resident);it!=town.jobs.end())return Assignment{resident,it->second};
    }
    return {};
}

uint64_t Service::workforce(uint64_t facility,uint64_t period)const{
    for(const auto& [planet,town]:settlements_){
        if(town.period!=period)continue;
        if(auto job=town.population.job(facility))return static_cast<uint64_t>(job->assigned);
    }
    return 0;
}

bool Service::occupied(uint64_t building)const{
    for(const auto& [planet,town]:settlements_){
        if(town.population.job(building)||std::ranges::any_of(town.homes,
            [&](const auto& entry){return entry.second==building;}))return true;
    }
    return false;
}

bool Service::valid_for(const Buildings& buildings,const HomeCatalog& catalog,
                        const std::function<bool(uint64_t)>& valid_planet)const{
    for(const auto& [planet,town]:settlements_){
        if(valid_planet&&!valid_planet(planet))return false;
        std::map<uint64_t,size_t> beds;
        for(const auto& [resident,home]:town.homes){
            const auto building=buildings.view(home);
            if(!building||building->planet!=planet||!housing(*building,catalog)||
               ++beds[home]>building->cells.size())return false;
        }
        for(const auto& [resident,facility]:town.jobs)
            if(!workplace(town.homes.at(resident),facility,buildings,catalog))return false;
    }
    return true;
}

void Service::forget_planet(uint64_t planet){settlements_.erase(planet);}

YAML::Node Service::save()const{
    YAML::Node result,rows(YAML::NodeType::Sequence);
    result["last_work"]=last_work_;
    for(const auto& [planet,town]:settlements_){
        YAML::Node row,residents(YAML::NodeType::Sequence);
        const auto stats=town.population.stats();
        row["planet"]=planet;
        row["period"]=town.period;
        row["arrivals"]=stats.arrivals;
        row["departures"]=stats.departures;
        for(const auto& [id,home]:town.homes){
            YAML::Node resident;
            resident["id"]=id;
            resident["home"]=home;
            resident["facility"]=town.jobs.contains(id)?town.jobs.at(id):0;
            residents.push_back(resident);
        }
        row["residents"]=residents;
        rows.push_back(row);
    }
    result["settlements"]=rows;
    return result;
}

bool Service::restore(const YAML::Node& snapshot){
    Service candidate;
    std::set<uint64_t> residents,facilities;
    try{
        if(!snapshot.IsMap()||snapshot.size()!=2||!snapshot["settlements"].IsSequence()||
           !snapshot["last_work"].IsMap())return false;
        for(const auto& entry:snapshot["last_work"]){
            const auto id=entry.first.as<uint64_t>(),period=entry.second.as<uint64_t>();
            if(!id||!period||period==UINT64_MAX||!candidate.last_work_.emplace(id,period).second)return false;
        }
        for(const auto& row:snapshot["settlements"]){
            if(!row.IsMap()||row.size()!=5||!row["residents"].IsSequence())return false;
            const auto planet=row["planet"].as<uint64_t>();
            if(!planet||candidate.settlements_.contains(planet))return false;
            auto& town=candidate.settlements_[planet];
            town.period=row["period"].as<uint64_t>();
            const auto arrivals=row["arrivals"].as<int64_t>(),departures=row["departures"].as<int64_t>();
            if(town.period==UINT64_MAX||!arrivals||!town.population.restore({arrivals,departures,{}})||
               static_cast<uint64_t>(arrivals-departures)!=row["residents"].size())return false;
            for(const auto& resident:row["residents"]){
                if(!resident.IsMap()||resident.size()!=3)return false;
                const auto id=resident["id"].as<uint64_t>(),home=resident["home"].as<uint64_t>();
                const auto facility=resident["facility"].as<uint64_t>();
                if(!id||!home||!residents.insert(id).second)return false;
                town.homes.emplace(id,home);
                if(!facility)continue;
                const auto last=candidate.last_work_.find(id);
                if(last==candidate.last_work_.end()||last->second!=town.period||
                   !facilities.insert(facility).second||!fill_job(town.population,facility))return false;
                town.jobs.emplace(id,facility);
            }
        }
    }catch(const YAML::Exception&){return false;}
    *this=std::move(candidate);
    return true;
}

} // namespace nautilus::business::civilization::population
