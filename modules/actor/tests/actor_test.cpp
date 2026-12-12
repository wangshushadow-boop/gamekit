#include "gamekit/actor/registry.hpp"
using namespace gamekit::actor;
struct Unit : Runtime {int cargo=0;};
int main(){
    Registry<Unit> units(2);
    units.assign_id(1,4);
    Unit ship;
    ship.id=8;ship.cargo=6;
    units.insert(ship,0);
    units.assign_id(1,7);
    try{units.assign_id(1,4);return 1;}catch(const std::logic_error&){}
    if(units.index_of(7)!=1||units.index_of(4)!=2||units[0].cargo!=6)return 2;
    auto& owner=units[0].controller;
    if(!owner.acquire(1,42)||owner.acquire(2,43)||owner.assign(ControllerKind::none))return 3;
    if(owner.release(43,ControllerKind::ai)||!owner.release(42,ControllerKind::none))return 4;
    if(!owner.acquire(2,44)||owner.release(42,ControllerKind::none))return 5;
    units.erase(7);
    if(units.index_of(4)!=1||units.index_of(7))return 6;
}
