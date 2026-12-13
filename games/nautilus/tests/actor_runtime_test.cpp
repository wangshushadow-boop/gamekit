#include "nautilus/ecs/world/actor_world.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include "nautilus/controllers/ai_controller.hpp"
#include <cstdlib>
#include <iostream>
#include <utility>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
int main(){
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(11)));
    CHECK(actors.append(ActorRuntime(22,{ControllerKind::ai})));
    actors[0].ensure_input();actors[0].ensure_ability();CHECK(actors.acquire(actors[0].id,1,1));

    auto& player=actors[0];auto& beast=actors[1];beast.profile.appearance=NAUTILUS_APPEARANCE_BEAST;
    CHECK(player.control&&player.combat&&!beast.control&&!beast.combat);
    CHECK(PlayerController::submit(player,1,0,0,NAUTILUS_PRIMARY_ACTION,22)==NAUTILUS_OK);
    CHECK(player.control->actions_.front().actor_id==11&&player.control->actions_.front().locked_id==22);
    CHECK(PlayerController::submit(beast,1,0,0,NAUTILUS_PRIMARY_ACTION,11)==NAUTILUS_OK);
    auto command=AIController::attack(22,11);
    CHECK(!player.start_action(command,1.,{},0));
    CHECK(beast.start_action(command,1.,{},0));
    CHECK(player.start_action(player.control->actions_.front(),.5,{},0));
    beast.action.state.advance(ActionGroup::body, .25);
    CHECK(beast.action.state.body().remaining()==.75&&player.action.state.body().remaining()==.5);
    beast.action.state.cancel(ActionGroup::body);
    beast.action.innate_target=11;
    CHECK(beast.start_action({innate_windup_action,11,{},22},.5,{},0));
    beast.action.state.advance(ActionGroup::body, .25);CHECK(beast.action.state.body().remaining()==.25);
    beast.set_mode(NAUTILUS_RETURN);
    CHECK(beast.action.state.body().remaining()==.25&&beast.presentation_mode()==NAUTILUS_WINDUP);
    beast.set_mode(NAUTILUS_REST);CHECK(!beast.action.state.body().active());
    const auto stale=player.control->actions_.front();
    CHECK(actors.replace(0,ActorRuntime(33)));
    CHECK(!actors.index_of(11)&&actors.index_of(33)==0&&actors.index_of(22)==1);
    auto* replacement=actors.find(33);
    CHECK(replacement&&!replacement->control&&!replacement->start_action(stale,1.,{},0));
    ActorRuntime rabbit(44,{ControllerKind::ai});rabbit.profile.appearance=NAUTILUS_APPEARANCE_RABBIT;
    CHECK(actors.append(std::move(rabbit)));
    CHECK(actors.index_of(44)==2&&actors[2].ai_controlled()&&!actors[2].control&&!actors[2].combat);
    return 0;
}
