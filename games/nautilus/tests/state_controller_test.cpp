#include "nautilus/surface/motion_state.hpp"
#include "local_game.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
using namespace nautilus;
namespace tag=nautilus::action_tags;
int main(int argc,char** argv){
    CHECK(argc==2);
    const std::filesystem::path root(argv[1]);
    const auto rules=load_action_policies(root/"templates/action/policies.yaml");
    const auto groups=load_group_rules(root/"templates/action/groups.yaml");
    const auto effects=load_status_rules(root/"templates/status/effects.yaml");
    CHECK(effects.guard_stun_interrupts&&effects.hit_stun_pauses);
    ActorWorld actors;
    CHECK(actors.append(ActorRuntime(11)));
    CHECK(actors.append(ActorRuntime(22,{ControllerKind::ai})));
    actors[0].ensure_input();actors[0].ensure_ability();CHECK(actors.acquire(actors[0].id,1,1));

    auto& actor=actors[0];
    actor.action.state.configure(groups);sync_surface_motion(actor);
    actor.control->walk_=1;
    auto context=StateContext{true,true,true};
    auto tags=actor.action.state.view(actor,context).tags();
    CHECK((tags&(tag::alive|tag::grounded|tag::moving|tag::armed|tag::guard_capable|tag::projectile_capable))==
        (tag::alive|tag::grounded|tag::moving|tag::armed|tag::guard_capable|tag::projectile_capable));
    // 允许移动与装备并行，但全身动作不能与切换组并行。
    CHECK(actor.start_action({NAUTILUS_QUICKSLOT_1,0,{},11},.3,rules.weapon_switch,tags));
    tags=actor.action.state.view(actor,context).tags();
    CHECK((tags&tag::switching)&&(tags&tag::moving));
    CHECK(!actor.start_action({NAUTILUS_PRIMARY_ACTION,22,{},11},.5,rules.attack,tags));
    actor.action.state.advance(ActionGroup::equipment, .3);
    CHECK(actor.action.state.finish(ActionGroup::equipment));
    CHECK(!(actor.action.state.view(actor,context).tags()&tag::switching));
    // 取消窗口优先于优先级；不允许取消则只缓存。
    auto attack=rules.attack;attack.granted_tags=tag::super_armor|tag::invulnerable;
    CHECK(actor.start_action({NAUTILUS_PRIMARY_ACTION,22,{},11},.5,attack,actor.action.state.view(actor,context).tags()));
    tags=actor.action.state.view(actor,context).tags();
    CHECK((tags&tag::attacking)&&(tags&tag::super_armor)&&(tags&tag::invulnerable));
    CHECK(actor.action.state.decide(rules.evade,tags,false,BufferMode::when_blocked)==Admission::buffer);
    CHECK(actor.action.state.decide(rules.evade,tags,true,BufferMode::when_blocked)==Admission::interrupt);
    CHECK(rules.jump.decide(tags,Conflict::occupied)==Admission::reject);
    actor.action.state.cancel(ActionGroup::body);
    CHECK(!(actor.action.state.view(actor,context).tags()&(tag::super_armor|tag::invulnerable|tag::attacking)));
    // 动作授予与定时效果可以叠加；结束其中一个来源不撤销另一个。
    timed::apply(actor.reaction.effects,timed::invulnerable,.4);
    CHECK(actor.start_action({NAUTILUS_PRIMARY_ACTION,22,{},11},.2,attack,actor.action.state.view(actor,context).tags()));
    actor.action.state.advance(ActionGroup::body, .2);
    CHECK(actor.action.state.finish(ActionGroup::body));
    tags=actor.action.state.view(actor,context).tags();
    CHECK((tags&tag::invulnerable)&&!(tags&tag::super_armor));
    actor.reaction.effects.advance(.4);
    CHECK(!(actor.action.state.view(actor,context).tags()&tag::invulnerable));
    timed::apply(actor.reaction.effects,timed::guard_stun,.2);
    CHECK(actor.action.state.view(actor,context).tags()&tag::staggered);
    CHECK(!actor.start_action({NAUTILUS_PRIMARY_ACTION,22,{},11},.5,attack,actor.action.state.view(actor,context).tags()));
    actor.reaction.effects.advance(.2);
    CHECK(!(actor.action.state.view(actor,context).tags()&tag::staggered));
    surface_height(actor)=1;sync_surface_motion(actor);tags=actor.action.state.view(actor,context).tags();
    CHECK((tags&tag::airborne)&&!(tags&tag::grounded));
    CHECK(actor.action.state.decide(rules.evade,tags,true,BufferMode::when_blocked)==Admission::buffer);
    CHECK(rules.air_jump.permits(tags));
    auto& beast=actors[1];beast.kind=NAUTILUS_BEAST;beast.ai.target_id=11;
    CHECK(beast.start_action({innate_contact_action,11,{},22},.8,{},0));
    CHECK(beast.action.state.view(beast).tags()&tag::poise_boosted);
    beast.set_mode(NAUTILUS_REST,1);
    CHECK((beast.action.state.view(beast).tags()&tag::dead)&&!(beast.action.state.view(beast).tags()&tag::poise_boosted));
    CHECK(beast.action.state.decide(rules.evade,beast.action.state.view(beast).tags(),true,BufferMode::when_blocked)==Admission::reject);
    actor.action.state.reset();actor.reaction.clear_reactions();
    CHECK(!actor.action.state.granted_tags()&&!actor.reaction.effects.tags());
    // 使用实际 LocalGame 的装备组，验证暂停清理待切换命令且不错误地执行交易。
    LocalGame game(root,42);game.grant_starter_items();
    CHECK(game->bind_quickslot(0,NAUTILUS_GEAR_BOW+1)==NAUTILUS_OK);
    CHECK(game->submit_input(1,0,0,NAUTILUS_QUICKSLOT_1)==NAUTILUS_OK);
    game.update(20);
    CHECK(game->quickbar().phase>=0&&game->quickbar().pending==NAUTILUS_GEAR_BOW+1);
    game.pause();
    CHECK(game->quickbar().phase<0&&game->quickbar().pending==0&&game->quickbar().held==NAUTILUS_GEAR_SWORD+1);
    // 调参时拒绝伪造生命周期标签，避免动作永久变为存活/死亡状态。
    std::ifstream in(root/"templates/combat/actions.yaml");
    std::string yaml((std::istreambuf_iterator<char>(in)),{});
    const auto pos=yaml.find("granted_tags: []");
    CHECK(pos!=std::string::npos);
    yaml.replace(pos,std::string("granted_tags: []").size(),"granted_tags: [alive]");
    bool rejected=false;
    try{game.apply_tuning(true,yaml.c_str(),true);}catch(const std::exception&){rejected=true;}
    CHECK(rejected);
    return 0;
}
