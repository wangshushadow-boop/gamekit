#include "gamekit/action/action_controller.hpp"
#include <iostream>
using namespace gamekit::action;
int main(){
    Groups<unsigned,2> actions;
    if(!actions.exclude(0,1)||!actions.start(0,1,.25,{},0,8))return 1;
    if(actions.start(1,2,.1,{},0)||!actions.channel(1).buffer.offer(2,50))return 1;
    auto checkpoint=actions.snapshot();
    actions.reset();
    if(!actions.restore(checkpoint))return 1;
    actions.channel(0).timeline.advance(.25);
    auto next=actions.channel(1).buffer.take();
    if(!actions.channel(0).timeline.finish()||!next||!actions.start(1,*next,.1,{},0))return 1;
    std::cout<<"active="<<actions.channel(1).timeline.id()<<'\n';
}
