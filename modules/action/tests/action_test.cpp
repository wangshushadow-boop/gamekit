#include "gamekit/action/action_controller.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace gamekit::action;
struct Intent{unsigned id;unsigned target;};
int main(){
    constexpr Tags alive=1,grounded=2,stunned=4,poisoned=8;
    constexpr Policy attack{60,alive|grounded,stunned},evade{80,alive|grounded,stunned};
    Controller<Intent> body,overlay;
    CHECK(!body.timeline.start(1,.56,attack,alive));
    CHECK(!body.timeline.start(1,.56,attack,alive|grounded|stunned));
    CHECK(body.timeline.start(1,.56,attack,alive|grounded|poisoned));
    CHECK(!body.timeline.start(2,.4,evade,alive|grounded));
    CHECK(overlay.timeline.start(3,1,attack,alive|grounded)); // 独立组可并行
    CHECK(body.timeline.serial()==1);
    body.timeline.advance(.2,true);CHECK(body.timeline.elapsed()==0);
    body.timeline.advance(.26);
    const std::array<CancelWindow,2> windows{{{1,0,.28},{2,.4,.56}}};
    CHECK(cancel_mask(body.timeline.elapsed(),windows)==1);
    body.timeline.advance(.02);CHECK(cancel_mask(body.timeline.elapsed(),windows)==0);
    CHECK(!body.timeline.finish());
    CHECK(body.buffer.offer({1,42},attack.priority));
    CHECK(!body.buffer.offer({1,43},attack.priority));
    CHECK(body.buffer.offer({2,7},evade.priority));
    CHECK(!body.buffer.offer({1,44},attack.priority));
    CHECK(!body.buffer.offer({2,8},evade.priority));
    body.timeline.advance(1);
    CHECK(body.timeline.complete()&&body.timeline.progress()==1);
    CHECK(body.timeline.finish());
    const auto next=body.buffer.take();CHECK(next&&next->id==2&&next->target==7&&body.buffer.empty());
    CHECK(body.timeline.start(next->id,.4,evade,alive|grounded));
    CHECK(body.timeline.serial()==2);
    body.timeline.advance(.1);body.timeline.cancel();
    CHECK(!body.timeline.active()&&body.timeline.remaining()==0&&overlay.timeline.active());
    body.buffer.offer({1,2},60);body.reset();
    CHECK(body.buffer.empty()&&!body.timeline.active());
    return 0;
}
