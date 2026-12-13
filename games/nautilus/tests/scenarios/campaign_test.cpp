#include "scenario.hpp"

using namespace nautilus;
using test::step;

namespace {
const std::string owner_key(64,'a'),buyer_key(64,'b');

uint64_t count(const CharacterData& data,std::string_view item){
    uint64_t n=0;
    for(const auto& stack:data.stacks)if(stack.definition_id==item)n+=stack.quantity;
    return n;
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    step("用正式生成器创建星系，两人登录，星主去主城接取日常任务");
    GameHost host(argv[1]);
    host.bootstrap_world(42,1,1);
    const auto first=host.connect_player(owner_key);
    const auto guest=host.connect_player(buyer_key);
    CHECK(first&&guest&&host.directory().home(first->player_id)==1);
    const auto home=first->address;
    const auto owner=first->player_id;
    const auto initial=host.capture_character(first->character_id);
    const auto other=host.capture_character(guest->character_id);
    auto& world=host.services();
    CHECK(world.delegate(*first,1,guest->player_id,WorldServices::Action::land,true));
    if(guest->address!=home)CHECK(host.move_player(*guest,home));
    InstanceAddress city{};
    for(const auto& [id,mount]:host.directory().mounts())
        if(!mount.planet_id&&host.directory().kind(id)==SceneKind::interior)city={mount.universe_id,id};
    const auto visitor=host.move_player(*first,city);
    CHECK(visitor);
    const auto daily=world.accept_daily(*visitor,3);
    CHECK(daily&&daily->item_definition_id=="nautilus_seed");
    const auto back=host.move_player(*visitor,home);
    CHECK(back&&!world.claim_survey(*first,daily->round));
    step("回家采集木材，领取种子，建设住宅、电厂、仓库、灵田和行星发动机");
    bool committed=false;
    CHECK(host.transact_asset(*back,1,1,"wood",asset::Command{asset::Action{NAUTILUS_GATHER_WOOD}},committed)==NAUTILUS_OK);
    CHECK(committed&&world.claim_survey(*back,daily->round));
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto plan=world.plan_build(*back,130,kind,{cell},cell+1);
        CHECK(plan&&world.build(*back,*plan));
        return plan->building.id;
    };
    const auto cabin=build(2,0),store=build(3,2),field=build(4,4),generator=build(7,6),engine=build(6,48);
    CHECK(world.move_in(*back,100,cabin)&&world.start_shift(*back,1,{{100,field}}));
    CHECK(world.connect(*back,0,{{generator,field,true,false,0},{field,store,true,false,2},{generator,engine,true,false,0}}));
    CHECK(world.power_grid(*back,1,generator,{{field,{1,0,1},1,store}}));
    const auto job=world.start_job(*back,field);
    CHECK(job&&count(host.capture_character(first->character_id),"nautilus_seed")==count(initial,"nautilus_seed"));
    step("星主离线跨过生产周期，重启后核对岗位、工时和待领产物");
    CHECK(host.disconnect_player(*back)&&host.advance_time(1600));
    auto next=GameHost::restore(argv[1],host.save(),false);
    const auto a=next->connect_player(owner_key),b=next->connect_player(buyer_key);
    CHECK(a&&b&&a->address==home&&b->address==home);
    auto& live=next->services();
    CHECK(live.offline_report(*a)->work_ms==30000&&live.settlement(1)->assignments.size()==1);
    CHECK(!live.claim_survey(*a,daily->round)&&!live.finish_job(*back,field,job->job_id,job->revision));
    CHECK(live.finish_job(*a,field,job->job_id,job->revision));
    step("将同一批灵草售给同行玩家，以货款购入星系中可达的无主私星");
    const WorldServices::Terms terms{300,b->character_id,a->character_id,"nautilus_spirit_herb",2,5,5,1,1600,1650};
    CHECK(live.trade(*b,*a,terms)&&live.fulfill(*b,*a,300,301,2,1));
    CHECK(next->capture_character(a->character_id).gold==initial.gold+10);
    CHECK(next->capture_character(b->character_id).gold==other.gold-10);
    CHECK(count(next->capture_character(b->character_id),terms.item)==2);
    // 只选取生成器已生成、沿途没有第三颗天体的目标，避免依赖固定星球编号。
    WorldServices::EngineeringRequest request{};
    for(const auto& [planet,location]:next->directory().placements()){
        if(!live.planet_quote(*a,planet))continue;
        const WorldServices::EngineeringRequest candidate{owner,1,engine,planet,location};
        const auto path=live.encounters(candidate);
        if(path.size()==1&&path.front().planet==planet){request=candidate;break;}
    }
    CHECK(request.target);
    const auto quote=live.planet_quote(*a,request.target);
    CHECK(quote&&quote->amount==10&&live.buy_planet(*a,302,*quote));
    CHECK(next->directory().owned_count(owner)==2&&next->capture_character(a->character_id).gold==initial.gold);
    step("声明期间禁止主动撞击，撤销后由原电网为行星工程供能");
    CHECK(live.safety(*a,1,true)&&!live.preview_engineering(*a,request)&&live.safety(*a,1,false));
    const auto preview=live.preview_engineering(*a,request);
    CHECK(preview&&preview->energy>0&&preview->energy<=10);
    CHECK(live.power_grid(*a,2,generator,{{engine,{preview->energy,0,0},1,0}}));
    const auto project=live.start_engineering(*a,*preview);
    CHECK(project&&live.advance_engineering(project->id)&&live.engineering(project->id)->complete);
    CHECK(!next->directory().planets().contains(request.target)&&next->directory().home(owner)==1);
    const auto seller=next->capture_character(a->character_id),buyer=next->capture_character(b->character_id);
    step("再次重启并重交任务、工单、交付、购星和工程请求，核对资产和世界唯一性");
    auto final=GameHost::restore(argv[1],next->save(),false);
    const auto one=final->connect_player(owner_key),two=final->connect_player(buyer_key);
    CHECK(one&&two&&one->address==home&&two->address==home);
    auto& saved=final->services();
    CHECK(!saved.claim_survey(*one,daily->round)&&!saved.finish_job(*one,field,job->job_id,job->revision));
    CHECK(saved.fulfill(*two,*one,300,301,2,1)&&saved.order(300)->remaining==0);
    CHECK(saved.buy_planet(*one,302,*quote)&&!saved.advance_engineering(project->id));
    CHECK(saved.building(engine)&&saved.building(field)&&saved.engineering(project->id)->complete);
    CHECK(final->directory().owned_count(owner)==1&&!final->directory().planets().contains(request.target));
    CHECK(final->directory().placements().at(1)==request.destination);
    test::same_assets(seller,final->capture_character(one->character_id));
    test::same_assets(buyer,final->capture_character(two->character_id));
}
