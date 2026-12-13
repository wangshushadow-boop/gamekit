#include "scenario.hpp"
#include <algorithm>
#include <cmath>

using namespace nautilus;
using test::step;
using VenueKind=business::civilization::city_services::Kind;

namespace {
uint32_t count(const CharacterData& character,std::string_view definition){
    uint32_t total=0;
    for(const auto& item:character.stacks)if(item.definition_id==definition)total+=item.quantity;
    return total;
}

void travel(GameHost& host,uint64_t leader,InstanceAddress to){
    auto& world=host.services();
    const auto team=world.membership(leader);
    CHECK(team&&world.travel_party(host.online_players().at(leader),team->revision,to));
}

// 跟随副本目标移动，交互时宿主只收到目标编号和挑战代次。
void activate(GameHost& host,const InstanceBinding& member){
    auto& world=host.services();
    const auto run=world.enter_challenge(member);
    CHECK(run&&!run->completed&&!world.interact_challenge(member,run->generation,run->target));
    const auto position=[&]{return std::get<CartesianPose>(host.character_location(member.character_id)->placement).position;};
    const auto delta=sub(run->target_position(),position());
    const auto direction=scale(delta,1./std::sqrt(dot(delta,delta)));
    CHECK(host.dispatch_input(member,1,input::Move{direction,direction,0,0,0,1,true})==NAUTILUS_OK);
    for(int i=0;i<100;++i){
        CHECK(host.update(20)==1);
        const auto remaining=sub(run->target_position(),position());
        if(dot(remaining,remaining)<.25)break;
    }
    CHECK(host.dispatch_input(member,2,input::Cancel{2,true})==NAUTILUS_OK);
    CHECK(world.interact_challenge(member,run->generation,run->target));
    CHECK(!world.interact_challenge(member,run->generation,run->target));
}

void fight(GameHost& host,const WorldServices::Event& event,const InstanceBinding& a,const InstanceBinding& b){
    CHECK(a.address==b.address);
    const auto& scene=host.surface_scene(a.address.instance_id);
    const auto orders=scene.npc_orders();
    const auto boss=std::ranges::find_if(orders,[&](const auto& order){
        return order.duty==business::civilization::npc::Duty::boss&&order.id==event.event_id&&order.round==event.round;
    });
    CHECK(boss!=orders.end());
    const auto ids=scene.npc_entities(*boss);
    CHECK(ids.size()==1);
    std::vector<nautilus_actor> actors(scene.actor_count());
    for(uint64_t frame=0;frame<500;++frame){
        if(host.services().current_event()->outcome==WorldServices::Outcome::defeated)return;
        actors.resize(scene.actor_count());
        scene.read_actors(actors);
        const auto target=std::ranges::find(actors,ids.front(),&nautilus_actor::id);
        CHECK(target!=actors.end());
        for(const auto& player:{a,b}){
            const auto pose=std::get<SurfacePose>(host.character_location(player.character_id)->placement).pose;
            const auto facing=toward(pose.p,target->p);
            const auto distance=angular(pose.p,target->p)*scene.radius();
            const auto move=distance>1.3?facing:Vec3{};
            const uint64_t seq=2*frame+10;
            CHECK(host.dispatch_input(player,seq,input::Move{move,facing,0,0,0,seq,true})==NAUTILUS_OK);
            if(frame%15==0&&distance<2.5)
                CHECK(host.dispatch_input(player,seq+1,input::Move{move,facing,0,NAUTILUS_PRIMARY_ACTION,ids.front(),0,false})==NAUTILUS_OK);
        }
        CHECK(host.update(20)==1);
    }
    CHECK(host.services().current_event()->outcome==WorldServices::Outcome::defeated);
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    host.bootstrap_world(42,1,1);
    auto& world=host.services();
    InstanceAddress city{};
    std::vector<InstanceAddress> rooms;
    for(const auto& [id,mount]:host.directory().mounts()){
        if(mount.planet_id)continue;
        const auto kind=host.directory().kind(id);
        if(kind==SceneKind::interior)city={mount.universe_id,id};
        if(kind==SceneKind::dungeon)rooms.push_back({mount.universe_id,id});
    }
    CHECK(city.instance_id&&rooms.size()>=2);
    step("四人从出生地进入黑洞主城，逛市场并查看赌场的规则和价格");
    const auto key=[](int id){return std::string(64,'0'+id);};
    for(int id=1;id<=4;++id){
        const auto guest=host.connect_player(key(id));
        CHECK(guest&&host.move_player(*guest,city));
    }
    auto player=[&](uint64_t id){return host.online_players().at(id);};
    auto gold=[&](uint64_t id){return host.capture_character(player(id).character_id).gold;};
    const auto guest=player(1);
    const auto market=world.venue(guest,2),casino=world.venue(guest,9);
    CHECK(market&&market->venue.kind==VenueKind::market&&world.visit(guest,{2,101,0,market->venue.rules_revision}));
    CHECK(casino&&casino->venue.kind==VenueKind::casino&&!casino->rules.empty()&&casino->venue.fee>0);
    const WorldServices::Visit ticket{9,102,casino->venue.fee,casino->venue.rules_revision};
    const auto balance=gold(1);
    CHECK(world.reserve(guest,9,50));
    const auto roll=world.visit(guest,ticket);
    CHECK(roll&&roll->payment&&!roll->replayed&&roll->result>=1&&roll->result<=6);
    step("付费掷骰后断线，重连同局核对点数、费用和旧会话失效");
    CHECK(host.disconnect_player(guest)&&!world.visit(guest,ticket)&&host.connect_player(key(1)));
    const auto replay=world.visit(player(1),ticket);
    CHECK(replay&&replay->replayed&&replay->result==roll->result&&gold(1)==balance-ticket.fee);
    CHECK(!world.visit(player(2),ticket));

    step("任务大厅接当日勘探委托，两支双人队分别接取副本委托");
    const auto daily=world.accept_daily(player(1),3);
    CHECK(daily&&!daily->completed&&!world.accept_daily(player(1),3));
    for(uint64_t leader:{1,3}){
        CHECK(world.create_party(player(leader))&&world.invite_member(player(leader),leader+1));
        CHECK(world.join_party(player(leader+1),leader));
        const auto room=rooms[leader/2];
        CHECK(!world.accept_challenge(player(leader+1),3,room)&&!world.accept_challenge(player(leader),2,room));
        CHECK(world.accept_challenge(player(leader),3,room)&&!world.accept_challenge(player(leader),3,room));
        travel(host,leader,room);
    }
    step("甲队队员打开机关，队长重连解除封印，乙队进度保持不变");
    const auto untouched=world.enter_challenge(player(3));
    CHECK(untouched&&!untouched->cleared);
    activate(host,player(2));
    const auto captain=player(1);
    CHECK(host.disconnect_player(captain)&&host.connect_player(key(1)));
    CHECK(!world.enter_challenge(captain)&&world.enter_challenge(player(1))->cleared==1);
    activate(host,player(1));
    CHECK(world.enter_challenge(player(2))->completed&&world.enter_challenge(player(3))==untouched);
    step("乙队独立完成机关和封印，四人各领取一份副本奖励");
    activate(host,player(3));
    activate(host,player(4));
    CHECK(world.enter_challenge(player(3))->completed&&world.enter_challenge(player(1))->completed);
    for(uint64_t id=1;id<=4;++id){
        const auto member=player(id);
        const auto run=world.enter_challenge(member);
        const auto berries=count(host.capture_character(member.character_id),"nautilus_berry");
        CHECK(run&&run->completed&&!run->claimed&&world.claim_challenge(member,run->generation));
        CHECK(!world.claim_challenge(member,run->generation)&&world.enter_challenge(member)->claimed);
        CHECK(count(host.capture_character(member.character_id),"nautilus_berry")==berries+1);
    }
    step("两队等待事件进入挑战阶段，按公告前往同一颗公共星球");
    const auto event=world.current_event();
    CHECK(event&&event->round==1);
    for(uint64_t i=0;i<event->ends_at&&world.current_event()->phase<3;++i)CHECK(host.update(20)==1);
    CHECK(world.current_event()->phase==3);
    const auto site=host.destination(event->universe,event->planet,0,1);
    CHECK(site);
    travel(host,1,*site);
    travel(host,3,*site);
    CHECK(host.update(20)==1&&!world.claim_event(player(1),event->event_id,event->round));
    step("采集木材完成日常委托，领取后拒绝重复领取");
    const auto seeds=count(host.capture_character(player(1).character_id),daily->item_definition_id);
    bool committed=false;
    CHECK(host.transact_asset(player(1),1,1,"wood",asset::Command{asset::Action{NAUTILUS_GATHER_WOOD}},committed)==NAUTILUS_OK);
    CHECK(committed&&world.claim_survey(player(1),daily->round)&&!world.claim_survey(player(1),daily->round));
    CHECK(count(host.capture_character(player(1).character_id),daily->item_definition_id)==seeds+daily->quantity);
    step("两位队长锁定同一首领，接近并攻击，核对实战贡献和获奖资格");
    fight(host,*event,player(1),player(3));
    const auto result=world.current_event();
    CHECK(result&&result->outcome==WorldServices::Outcome::defeated&&result->credit.size()==2);
    const auto id=result->event_id,round=result->round;
    const std::vector<uint64_t> winners{1,3};
    CHECK(world.winners(id,round)==winners&&!world.claim_event(player(2),id,round));
    const auto first=gold(1),second=gold(3);
    CHECK(world.claim_event(player(1),id,round)&&gold(1)==first+result->credit.at(1));
    step("甲队队长领奖后重启，乙队队长补领，核对已领、待领与余额");
    auto saved=GameHost::restore(argv[1],host.save(),false);
    const auto a=saved->connect_player(key(1)),b=saved->connect_player(key(3));
    CHECK(a&&b&&saved->services().current_event()==world.current_event());
    CHECK(!saved->services().claim_event(*a,id,round)&&saved->services().claim_event(*b,id,round));
    CHECK(!saved->services().claim_event(*b,id,round)&&!saved->services().claim_survey(*a,daily->round));
    CHECK(saved->capture_character(a->character_id).gold==first+result->credit.at(1));
    CHECK(saved->capture_character(b->character_id).gold==second+result->credit.at(3));
    CHECK(saved->services().event(id,round)->claimed.size()==2);
}
