#include "gamekit/actor/registry.hpp"
#include <iostream>
#include <utility>
using namespace gamekit::actor;
int main(){
    Registry<> actors;
    if(!actors.append({17})||!actors.acquire(17,3,42))return 1;
    auto saved=actors.capture();
    if(!actors.release(17,42,ControllerKind::ai)||!actors.restore(std::move(saved)))return 2;
    const auto* actor=actors.find_by_session(42);
    if(!actor)return 3;
    std::cout<<"actor="<<actor->id<<" player="<<actor->controller().player_id<<'\n';
}
