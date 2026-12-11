#include "nautilus/actor/actor_registry.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include <cstdlib>
#include <iostream>
#include <utility>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(){
    ActorRegistry actors(2);actors[0].enable_weapon_control();actors[0].controller={ControllerKind::player,1,1};
    actors.assign_id(0,11);actors.assign_id(1,22);
    auto& player=actors[0];auto& beast=actors[1];beast.kind=NAUTILUS_BEAST;
    CHECK(player.control&&player.combat&&!beast.control&&!beast.combat);
    CHECK(PlayerController::submit(player,1,0,0,NAUTILUS_PRIMARY_ACTION,22)==NAUTILUS_OK);
    CHECK(player.control->actions_.front().actor_id==11&&player.control->actions_.front().locked_id==22);
    CHECK(PlayerController::submit(beast,1,0,0,NAUTILUS_PRIMARY_ACTION,11)==NAUTILUS_INVALID_ARGUMENT);
    auto command=AIController::attack(22,11);
    CHECK(!player.start_action(command,1.,{},0));
    CHECK(beast.start_action(command,1.,{},0));
    CHECK(player.start_action(player.control->actions_.front(),.5,{},0));
    beast.state.body().timeline.advance(.25);
    CHECK(beast.state.body().timeline.remaining()==.75&&player.state.body().timeline.remaining()==.5);
    beast.target_id=11;beast.set_mode(NAUTILUS_WINDUP,.5);
    beast.advance_mode(.25);CHECK(beast.mode_remaining()==.25);
    // 受击期间不推进前摇，恢复后继续同一时钟。
    CHECK(beast.mode_remaining()==.25);
    beast.advance_mode(.25);CHECK(beast.mode_remaining()==0);
    beast.set_mode(NAUTILUS_CHARGE,.8);CHECK(beast.state.body().timeline.active());
    beast.set_mode(NAUTILUS_RETURN);CHECK(!beast.state.body().timeline.active());
    actors.assign_id(0,33);
    CHECK(!actors.index_of(11)&&actors.index_of(33)==0&&actors.index_of(22)==1);
    player.state.body().reset();CHECK(!player.start_action(player.control->actions_.front(),1.,{},0));
    ActorRuntime rabbit;rabbit.id=44;rabbit.kind=NAUTILUS_RABBIT;
    actors.append(std::move(rabbit));CHECK(actors.index_of(44)==2&&!actors[2].control&&!actors[2].combat);
    return 0;
}
