#include "nautilus/business/expedition/vehicles.hpp"
#include "gamekit/interaction/interaction.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <yaml-cpp/yaml.h>

namespace nautilus::business::expedition::vehicles {
namespace {
using gamekit::vehicle::Vehicle;

bool occupy(Vehicle& seats,uint64_t character,size_t seat,bool can_drive){
    return seats.seat_of(character)?seats.change_seat(character,seat,can_drive):seats.board(character,seat,can_drive);
}
}

std::vector<uint64_t> VehicleView::crew()const{
    auto occupants=seats;
    std::erase(occupants,0);
    return occupants;
}

bool Service::create(uint64_t ship,InstanceAddress address,size_t seat_count,std::vector<uint64_t> cargo){
    if(!ship||ships_.contains(ship)||!address.universe_id||!address.instance_id||
       !seat_count||!Vehicle(0).validate_config({seat_count}))return false;
    const std::set<uint64_t> ids(cargo.begin(),cargo.end());
    if(ids.contains(0)||ids.size()!=cargo.size())return false;
    for(const auto& [id,other]:ships_)
        for(auto container:other.cargo)if(ids.contains(container))return false;
    ships_.emplace(ship,Ship{address,Vehicle(seat_count),std::move(cargo)});
    return true;
}

std::optional<VehicleView> Service::view(uint64_t ship)const{
    const auto it=ships_.find(ship);
    if(it==ships_.end())return {};
    const auto& state=it->second;
    return VehicleView{ship,state.revision,state.address,state.seats.capture().occupants,state.cargo};
}

uint64_t Service::aboard(uint64_t character)const noexcept{
    for(const auto& [id,ship]:ships_)if(ship.seats.seat_of(character))return id;
    return 0;
}

bool Service::at(InstanceAddress address)const noexcept{
    for(const auto& [id,ship]:ships_)if(ship.address==address)return true;
    return false;
}

bool Service::refit(uint64_t ship,size_t seat_count){
    const auto it=ships_.find(ship);
    if(it==ships_.end()||!seat_count||it->second.revision>=UINT64_MAX-1)return false;
    auto& state=it->second;
    if(state.seats.config().seat_count==seat_count||!state.seats.apply_config({seat_count}))return false;
    ++state.revision;
    return true;
}

std::optional<OccupancyPlan> Service::plan_board(uint64_t ship,size_t seat,uint64_t character,Eligibility eligibility)const{
    const auto it=ships_.find(ship);
    if(it==ships_.end()||!character||!eligibility.can_board)return {};
    const auto& state=it->second;
    if(state.address!=eligibility.address||state.revision>=UINT64_MAX-1)return {};
    const auto current=aboard(character);
    if(current&&current!=ship)return {};
    // 舱内换座无需再次接近舱门。
    const gamekit::interaction::Query query{eligibility.reach_m};
    if(!current&&query.check({ship,eligibility.distance_m})!=gamekit::interaction::Error::none)return {};
    auto seats=state.seats;
    if(!occupy(seats,character,seat,eligibility.can_drive))return {};
    return OccupancyPlan{ship,state.revision,character,seat};
}

bool Service::commit(const OccupancyPlan& plan,Eligibility current){
    const auto checked=plan_board(plan.ship,plan.seat,plan.character,current);
    if(!checked||checked->revision!=plan.revision)return false;
    auto& state=ships_.at(plan.ship);
    if(!occupy(state.seats,plan.character,plan.seat,current.can_drive))return false;
    ++state.revision;
    return true;
}

bool Service::leave(uint64_t ship,uint64_t character){
    const auto it=ships_.find(ship);
    if(it==ships_.end()||it->second.revision>=UINT64_MAX-1||!it->second.seats.leave(character))return false;
    ++it->second.revision;
    return true;
}

bool Service::handover(uint64_t ship,uint64_t from,uint64_t to,Eligibility current){
    const auto it=ships_.find(ship);
    if(it==ships_.end()||!current.can_board||current.address!=it->second.address||
       it->second.revision>=UINT64_MAX-1||!it->second.seats.handover(from,to,current.can_drive))return false;
    ++it->second.revision;
    return true;
}

std::optional<MotionStep> Service::drive(uint64_t ship,uint64_t character,Eligibility current,
    Vec3 direction,double speed_mps,double dt)const{
    const auto it=ships_.find(ship);
    if(it==ships_.end()||!character||it->second.seats.driver()!=character||
       current.address!=it->second.address||!current.can_drive||!current.can_board||
       !valid_unit(direction)||speed_mps<=0||dt<=0||!std::isfinite(speed_mps*dt))return {};
    MotionStep step;
    step.delta=scale(direction,speed_mps*dt);
    return step;
}

bool Service::transfer(const VehicleView& expected,InstanceAddress destination){
    if(!destination.universe_id||!destination.instance_id||destination==expected.address||
       expected.revision>=UINT64_MAX-1||view(expected.ship)!=expected)return false;
    auto& state=ships_.at(expected.ship);
    state.address=destination;
    ++state.revision;
    return true;
}

bool Service::valid_for(const std::function<bool(InstanceAddress)>& valid_address,
    const std::function<bool(uint64_t,InstanceAddress)>& valid_crew)const{
    for(const auto& [id,state]:ships_){
        if(!valid_address(state.address))return false;
        for(auto character:state.seats.capture().occupants)
            if(character&&!valid_crew(character,state.address))return false;
    }
    return true;
}

YAML::Node Service::save()const{
    YAML::Node ships(YAML::NodeType::Sequence);
    for(const auto& [id,state]:ships_){
        YAML::Node row;
        row["ship"]=id;
        row["revision"]=state.revision;
        row["universe_id"]=state.address.universe_id;
        row["instance_id"]=state.address.instance_id;
        row["seats"]=state.seats.capture().occupants;
        row["cargo"]=state.cargo;
        ships.push_back(row);
    }
    return ships;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    Service candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=6)return false;
            const auto ship=row["ship"].as<uint64_t>();
            const auto revision=row["revision"].as<uint64_t>();
            const InstanceAddress address{row["universe_id"].as<uint64_t>(),row["instance_id"].as<uint64_t>()};
            auto seats=row["seats"].as<std::vector<uint64_t>>();
            uint64_t count=0;
            for(auto character:seats)if(character){
                if(candidate.aboard(character))return false;
                ++count;
            }
            if(revision<=count||revision==UINT64_MAX||
               !candidate.create(ship,address,seats.size(),row["cargo"].as<std::vector<uint64_t>>()))return false;
            auto& state=candidate.ships_.at(ship);
            if(!state.seats.restore({std::move(seats)}))return false;
            state.revision=revision;
        }
    }catch(const YAML::Exception&){return false;}
    ships_=std::move(candidate.ships_);
    return true;
}

} // namespace nautilus::business::expedition::vehicles
