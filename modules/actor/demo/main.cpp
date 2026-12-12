#include "gamekit/actor/registry.hpp"
#include <iostream>
using namespace gamekit::actor;
int main(){
    Registry<> actors;
    actors.append({17});
    if(!actors.acquire(17,3,42))return 1;
    auto saved=actors.capture();
    if(!actors.release(17,42,ControllerKind::ai)||!actors.restore(std::move(saved)))return 2;
    std::cout<<"player="<<actors[0].controller().player_id<<'\n';
    return actors[0].player_controlled()?0:3;
}
