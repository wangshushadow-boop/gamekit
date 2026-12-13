#include "scenario.hpp"
#include "../building_ids.hpp"
#include <algorithm>
#include <array>

using namespace nautilus;
using test::step;

namespace {
constexpr uint64_t solo=11,leader=12,member=13;
constexpr InstanceAddress mine{1,71},home{1,81},rival{1,91},space{1,101};
constexpr WorldServices::Target invasion{8,1,1,81};
using Action=WorldServices::Action;
using Status=business::community::law_enforcement::Status;

InstanceBinding player(const GameHost& host,uint64_t id){return host.online_players().at(id);}
auto pilots(const GameHost& host){return std::array{player(host,leader),player(host,solo)};}

void prepare(GameHost& host){
    CHECK(host.create_universe(1,42)&&host.define_scene({1,SceneKind::surface,true}));
    for(auto planet:{7u,8u,9u}){
        CHECK(host.create_planet({planet,42,1,planet==7})&&host.place_planet(planet,{1,2000*int64_t(planet)}));
        const auto instance=planet*10+1;
        CHECK(host.create_instance(instance,1)&&host.mount_instance(instance,{1,planet}));
    }
    CHECK(host.define_scene({2,SceneKind::space})&&host.create_instance(space.instance_id,2));
    CHECK(host.mount_instance(space.instance_id,{1}));
    for(auto id:{solo,leader,member}){
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
        CHECK(host.attach_player(id,id,mine));
    }
}

int32_t asset_command(GameHost& host,uint64_t id,std::string name,asset::Command command){
    bool committed=false;
    const auto previous=host.asset_receipt(id);
    const auto serial=previous?previous->serial+1:1;
    const auto result=host.transact_asset(player(host,id),host.state().tick*100+serial,serial,name,command,committed);
    CHECK(committed);
    return result;
}

// 按当前球面位置靠近并锁定对手，战果只取宿主实际结算的命中。
void attack(GameHost& host,uint64_t actor,uint64_t victim,uint64_t planet,uint64_t post,bool once=false){
    const auto from=player(host,actor);
    const auto initial=host.capture_character(victim).hp;
    const auto& scene=host.surface_scene(from.address.instance_id);
    for(int frame=0;frame<600;++frame){
        const auto self=spatial_position(host.character_location(actor)->placement);
        const auto target=spatial_position(host.character_location(victim)->placement);
        const auto facing=toward(self,target);
        const auto distance=angular(self,target)*scene.radius();
        const auto move=distance>1.3?facing:distance<.6?scale(facing,-1):Vec3{};
        const auto seq=100*host.state().tick+50;
        CHECK(host.dispatch_input(from,seq,input::Move{move,facing,0,0,0,seq,true})==NAUTILUS_OK);
        if(frame%15==0&&distance<2.5)
            CHECK(host.dispatch_input(from,seq+1,input::Move{move,facing,0,NAUTILUS_PRIMARY_ACTION,
                                                            host.character_entity(victim),0,false})==NAUTILUS_OK);
        CHECK(host.update(20)==1);
        if(once?host.capture_character(victim).hp<initial:host.services().contest(planet,post)->winner!=0)return;
    }
    CHECK(false);
}

void recover(GameHost& host,uint64_t id){
    for(int i=0;i<500&&host.capture_character(id).hp==0;++i)CHECK(host.update(20)==1);
    CHECK(host.capture_character(id).hp>0);
}

void public_mine(GameHost& host){
    auto& world=host.services();
    step("独行玩家在公共矿区搭建私人仓库，存入三枚浆果");
    const auto initial=host.capture_character(solo);
    const auto berries=std::ranges::find(initial.stacks,"nautilus_berry",&SavedStack::definition_id);
    CHECK(berries!=initial.stacks.end()&&!world.membership(solo)->guild);
    CHECK(asset_command(host,solo,"craft",asset::Craft{test_buildings::warehouse})==NAUTILUS_CRAFTED);
    CHECK(asset_command(host,solo,"store",asset::Build{test_buildings::warehouse,NAUTILUS_ASSET_PRIVATE})==NAUTILUS_PLACED);
    const auto& scene=host.surface_scene(mine.instance_id);
    CHECK(scene.buildings().size()==1);
    const auto store=scene.buildings().front().id;
    CHECK(asset_command(host,solo,"deposit",asset::Facility{store,NAUTILUS_DEPOSIT,berries->item_id,3})==NAUTILUS_OK);
    auto stored=[&]{
        std::vector<nautilus_player_item> items;
        CHECK(scene.player_warehouse_items(player(host,solo).session,store,items)==NAUTILUS_OK);
        CHECK(items.size()==1&&items.front().quantity==3&&std::string_view(items.front().definition_id)=="nautilus_berry");
        return items.front().id;
    };
    const auto stack=stored();
    const asset::Facility withdraw{store,NAUTILUS_WITHDRAW,stack,1};
    CHECK(asset_command(host,leader,"withdraw",withdraw)==NAUTILUS_DENIED);
    step("公会会长在同一矿区建造营地，首轮独行玩家获胜，重复开战与同时争夺另一目标被拒绝");
    CHECK(host.organization_action(leader,1,0,0)==NAUTILUS_OK&&world.membership(leader)->guild==leader);
    const auto camp=world.plan_build(player(host,leader),130,test_buildings::cabin,{0},1);
    CHECK(camp&&world.build(player(host,leader),*camp)&&camp->building.owner==leader);
    const auto members=pilots(host);
    const auto contest=[&](uint64_t round,uint64_t region=130){
        return world.open_contest({7,region,round,mine.instance_id},members);
    };
    CHECK(contest(1)&&!contest(1)&&!contest(1,131));
    attack(host,solo,leader,7,130);
    const auto first=world.contest(7,130);
    CHECK(first&&first->winner==solo&&first->control&&!first->control->guild&&first->control->round==1);
    CHECK(first->losses.size()==1&&first->losses.front().defeated==leader&&!host.directory().owner(7));
    recover(host,leader);
    step("第二轮会长与新成员共同夺得矿区，原仓库物品和权限保持不变，星球仍为无主");
    CHECK(host.organization_action(leader,2,member,0)==NAUTILUS_OK);
    CHECK(host.organization_action(member,3,leader,0)==NAUTILUS_OK&&world.membership(member)->guild==leader);
    const std::array guild{player(host,leader),player(host,member)};
    const std::array all{guild[0],guild[1],player(host,solo)};
    constexpr WorldServices::Target next{7,130,2,mine.instance_id};
    CHECK(!contest(1)&&!world.open_contest(next,guild)&&world.open_contest(next,all));
    CHECK(host.organization_action(member,4,0,0)==NAUTILUS_DENIED&&!world.create_party(guild[0]));
    attack(host,leader,solo,7,130);
    recover(host,solo);
    const auto second=world.contest(7,130);
    CHECK(second&&second->winner==leader&&second->control&&second->control->guild==leader&&second->control->round==2);
    CHECK(second->losses.size()==1&&second->losses.front().defeated==solo&&!host.directory().owner(7));
    CHECK(!contest(2)&&world.building(camp->building.id)==camp->building);
    CHECK(asset_command(host,leader,"withdraw",withdraw)==NAUTILUS_DENIED&&stored()==stack);
    CHECK(asset_command(host,solo,"withdraw",withdraw)==NAUTILUS_OK);
}

void sail(GameHost& host,uint64_t id,InstanceAddress to,uint64_t request){
    auto& world=host.services();
    const auto from=player(host,id);
    const auto voyage=world.voyage(from,id,to,id);
    CHECK(voyage&&world.sail(from,*voyage,0,request));
    CHECK(player(host,id).address==to&&world.ship(id)->address==to);
}

WorldServices::Incident intercept(GameHost& host){
    auto& world=host.services();
    step("双方购入各自的私人星球，分别驾驶飞船从矿区进入太空");
    CHECK(world.set_route(1,mine,space,0,1)&&world.set_route(2,space,home,0,1));
    CHECK(world.set_route(3,home,space,0,1)&&world.set_route(4,space,rival,0,1));
    for(auto id:{solo,leader}){
        const auto who=player(host,id);
        const auto quote=world.planet_quote(who,id==solo?8:9);
        CHECK(quote&&world.buy_planet(who,id,*quote));
        CHECK(world.create_ship(id,mine,1)&&world.board(who,id,0,1,2));
        sail(host,id,space,100+id);
    }
    step("两艘船在私人星球航路遭遇，核对首次报警、倒计时和交战中禁止声明");
    CHECK(world.disembark(player(host,leader),leader)&&!world.open_contest(invasion,pilots(host)));
    CHECK(world.board(player(host,leader),leader,0,1,2)&&world.open_contest(invasion,pilots(host)));
    const auto orbit=world.contest(8,1);
    CHECK(orbit&&!orbit->landed&&orbit->attacker==leader&&orbit->owner==solo);
    const auto report=world.incident(orbit->response_id);
    CHECK(report&&report->status==Status::pending&&report->first_invasion_tick==host.state().tick);
    CHECK(report->arrival==host.state().tick+300&&report->policy.count==2);
    CHECK(!world.safety(player(host,solo),8,true)&&!world.safety(player(host,leader),9,true));
    CHECK(host.advance_time(host.state().tick+10)&&!world.open_contest(invasion,pilots(host)));
    CHECK(world.incident(orbit->response_id)==report);
    return *report;
}

void reinforce(GameHost& host,const WorldServices::Incident& report){
    auto& world=host.services();
    const auto& scene=host.surface_scene(home.instance_id);
    auto deployed=[&]{
        size_t count=0;
        for(const auto& order:scene.npc_orders()){
            if(order.duty!=business::civilization::npc::Duty::reinforcement)continue;
            CHECK(order.id==report.response_id&&order.target==leader&&order.level==report.policy.level);
            CHECK(order.strength==report.policy.strength&&order.count==report.policy.count);
            count+=scene.npc_entities(order).size();
        }
        return count;
    };
    CHECK(host.advance_time(report.arrival-1)&&!deployed()&&world.incident(report.response_id)==report);
    CHECK(host.advance_time(report.arrival)&&deployed()==report.policy.count);
    CHECK(world.incident(report.response_id)->status==Status::dispatched&&world.reinforcements().empty());
    CHECK(host.update(20)==1&&deployed()==report.policy.count);
}

void defend(GameHost& host,const WorldServices::Incident& first){
    auto& world=host.services();
    step("重启后仍为原太空战局，调整警力，双方沿原航路登陆并下船");
    CHECK(world.incident(first.response_id)==first&&!world.contest(8,1)->landed);
    host.apply_section("community.territory.police_delay_ticks","40",false);
    host.apply_section("community.territory.police_count","3",false);
    host.apply_section("community.territory.police_level","4",false);
    host.apply_section("community.territory.police_strength","5",false);
    for(auto id:{solo,leader})sail(host,id,home,200+id);
    CHECK(!world.open_contest(invasion,pilots(host)));
    for(auto id:{solo,leader})CHECK(world.disembark(player(host,id),id));
    CHECK(world.open_contest(invasion,pilots(host))&&world.contest(8,1)->landed);
    CHECK(world.contest(8,1)->response_id==first.response_id&&!world.safety(player(host,solo),8,true));
    CHECK(!host.move_player(player(host,leader),mine)&&!host.move_player(player(host,solo),mine));
    step("入侵者命中后重复攻击不推迟增援，原定时刻只出现两名警员");
    attack(host,leader,solo,8,1,true);
    CHECK(!world.open_contest(invasion,pilots(host)));
    attack(host,leader,solo,8,1,true);
    CHECK(world.incident(first.response_id)==first);
    reinforce(host,first);
    attack(host,solo,leader,8,1);
    CHECK(world.contest(8,1)->winner==solo&&world.incident(first.response_id)->status==Status::closed);
    CHECK(host.directory().owner(8)==solo);
    recover(host,leader);
    step("下一轮采用新警力，四十步后派三名警员，警员击败入侵者归守方获胜");
    CHECK(world.open_contest({8,1,2,home.instance_id},pilots(host)));
    const auto second=world.incident(world.contest(8,1)->response_id);
    CHECK(second&&second->response_id!=first.response_id&&second->arrival==host.state().tick+40);
    CHECK(second->policy.count==3&&second->policy.level==4&&second->policy.strength==5);
    reinforce(host,*second);
    for(int i=0;i<1000&&!world.contest(8,1)->winner;++i)CHECK(host.update(20)==1);
    const auto result=world.contest(8,1);
    CHECK(result&&result->winner==solo&&result->control&&result->control->round==2);
    CHECK(world.incident(second->response_id)->status==Status::closed&&host.directory().owner(8)==solo);
    recover(host,leader);
}

void protect(GameHost& host){
    auto& world=host.services();
    step("声明等待期间保留即时许可，拒绝会被声明中断的新战局，生效后双方都不能发起私人星球进攻");
    host.apply_section("community.territory.declaration_wait_ticks","5",false);
    CHECK(world.safety(player(host,solo),8,true)&&host.advance_time(host.state().tick+4));
    CHECK(world.access(leader,8,Action::attack).allowed&&world.access(solo,9,Action::attack).allowed);
    CHECK(!world.open_contest({8,1,3,home.instance_id},pilots(host))&&!world.incident(3));
    CHECK(host.update(20)==1);
    using Reason=business::community::property::Reason;
    for(auto action:{Action::attack,Action::damage,Action::collision}){
        CHECK(world.access(leader,8,action).reason==Reason::protected_target);
        CHECK(world.access(solo,9,action).reason==Reason::protected_attacker);
    }
    CHECK(!world.open_contest({8,1,3,home.instance_id},pilots(host)));
    for(auto id:{solo,leader}){
        CHECK(world.board(player(host,id),id,0,1,2));
        sail(host,id,space,300+id);
    }
    const std::array reversed{player(host,solo),player(host,leader)};
    CHECK(!world.open_contest({9,1,1,rival.instance_id},reversed)&&!world.contest(9,1));
    CHECK(!world.open_contest({8,1,3,home.instance_id},pilots(host)));
    CHECK(world.contest(8,1)->target.round==2&&!world.incident(3));
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    auto host=std::make_unique<GameHost>(argv[1]);
    prepare(*host);
    public_mine(*host);
    const auto first=intercept(*host);
    const auto saved=host->save();
    host.reset();
    host=GameHost::restore(argv[1],saved,false);
    for(auto id:{solo,leader})CHECK(host->attach_player(id,id,space));
    CHECK(host->services().contest(7,130)->control->guild==leader&&!host->directory().owner(7));
    defend(*host,first);
    protect(*host);
}
