#include "scenario.hpp"
#include <algorithm>

using namespace nautilus;
using test::step;
namespace {
using Action=WorldServices::Action;
using Kind=WorldServices::Relocation::Kind;
constexpr uint64_t owner=11,pilot=12,guest=13,traveler=14;
constexpr InstanceAddress home{1,71},target{1,81},port{1,91};
constexpr PlanetPlacement origin{1,2000},moved{1,4000},collision{1,6000},foreign{1,4000,2000};

std::string login(uint64_t player){return std::string(64,char('a'+player-owner));}

void prepare(GameHost& host){
    CHECK(host.create_universe(1,42)&&host.define_scene({1,SceneKind::surface,true}));
    auto planet=[&](uint64_t id,PlanetPlacement at,InstanceAddress address){
        CHECK(host.create_planet({id,42,1,false})&&host.place_planet(id,at));
        CHECK(host.create_instance(address.instance_id,1)&&host.mount_instance(address.instance_id,{1,id}));
    };
    planet(7,origin,home);
    planet(8,collision,target);
    planet(9,foreign,port);
    CHECK(host.set_spawn(1,home.instance_id));
    for(auto id:{owner,pilot,guest,traveler})
        CHECK(host.create_player(id,login(id))&&host.create_character(id)&&host.assign_character_owner(id,id));
    CHECK(host.claim_planet(owner,7)&&host.claim_planet(pilot,9));
    CHECK(host.attach_player(owner,owner,home)&&host.attach_player(pilot,pilot,port));
    CHECK(host.attach_player(guest,guest,target)&&host.attach_player(traveler,traveler,target));
    auto& services=host.services();
    CHECK(services.delegate(host.online_players().at(owner),7,pilot,Action::land,true));
    CHECK(services.create_ship(21,port,1)&&services.set_route(31,port,target,1,0));
    CHECK(services.board(host.online_players().at(pilot),21,0,1,2));
}

uint32_t fuel(const GameHost& host){
    uint32_t wood=0;
    for(const auto& stack:host.capture_character(owner).stacks)
        if(stack.definition_id=="nautilus_wood")wood+=stack.quantity;
    return wood;
}

// 从实际起航存档复现撞击前新增建筑，拒绝时不吞掉建材、建筑或发动机本期配额。
void check_conflict(const GameHost& host,uint64_t project,uint64_t engine){
    auto other=GameHost::restore(host.data_root(),host.save(),false);
    auto& services=other->services();
    const auto a=other->connect_player(login(owner));
    CHECK(a&&a->address==home);
    const auto landing=other->move_player(*a,target);
    CHECK(landing);
    const auto cabin=services.plan_build(*landing,130,2,{0},1);
    CHECK(cabin&&services.build(*landing,*cabin)&&other->move_player(*landing,home));
    const auto before=other->save();
    CHECK(!services.advance_engineering(project)&&before==other->save());
    CHECK(services.building(cabin->building.id)==cabin->building&&services.building(engine));
    CHECK(other->directory().placements().at(7)==moved&&other->directory().placements().at(8)==collision);
    CHECK(other->directory().home(owner)==8&&services.supply(engine)->available.energy==2);
    CHECK(other->character_location(guest)->address==target&&other->character_location(traveler)->address==target);
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    prepare(host);
    auto& services=host.services();
    auto player=[&]{return host.online_players().at(owner);};
    auto captain=[&]{return host.online_players().at(pilot);};
    step("在家园建住宅、发电厂和行星发动机，接入电网并安置居民");
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto plan=services.plan_build(player(),130,kind,{cell},cell+1);
        CHECK(plan&&services.build(player(),*plan));
        return plan->building;
    };
    const auto cabin=build(2,0),plant=build(7,4),engine=build(6,6);
    CHECK(services.move_in(player(),101,cabin.id));
    CHECK(services.connect(player(),0,{{plant.id,engine.id,true,false,0}}));
    const auto ground=services.ground(7,130);
    const auto residents=services.settlement(7);
    const auto wood=fuel(host);
    auto power=[&](uint64_t period,int64_t units){
        const std::vector<WorldServices::Demand> demands{{engine.id,{units,0,0},1,0}};
        CHECK(!services.power_grid(player(),period,cabin.id,demands));
        CHECK(services.power_grid(player(),period,plant.id,demands));
        CHECK(!services.power_grid(player(),period,plant.id,demands)&&fuel(host)==wood-period);
    };

    step("预览迁移轨迹，拒绝穿越黑洞、冒用星主和重复点火");
    const WorldServices::EngineeringRequest blocked{owner,7,engine.id,0,{1,-2000}};
    const auto hits=services.encounters(blocked);
    CHECK(hits.size()==1&&!hits.front().planet&&!services.preview_engineering(player(),blocked));
    const WorldServices::EngineeringRequest move{owner,7,engine.id,0,moved};
    CHECK(!services.preview_engineering(captain(),move));
    const auto draft=services.preview_engineering(player(),move);
    CHECK(draft&&draft->origin==origin&&draft->energy==2&&!services.engineering(draft->id));
    const auto project=services.start_engineering(player(),*draft);
    CHECK(project==draft&&!services.start_engineering(player(),*draft)&&!services.advance_engineering(project->id));
    step("两轮实际燃料推进，停机和重复推进不耗电，断线重连后恢复剩余航程");
    power(1,1);
    CHECK(services.advance_engineering(project->id)&&!services.advance_engineering(project->id));
    CHECK(services.engineering(project->id)->spent==1&&host.directory().placements().at(7)==origin);
    CHECK(services.pause_engineering(player(),project->id,true));
    power(2,1);
    CHECK(!services.advance_engineering(project->id)&&services.supply(engine.id)->available.energy==1);
    const auto old=player();
    CHECK(host.disconnect_player(old)&&host.connect_player(login(owner)));
    CHECK(!services.pause_engineering(old,project->id,false)&&services.pause_engineering(player(),project->id,false));
    CHECK(services.advance_engineering(project->id)&&services.engineering(project->id)->complete);
    CHECK(host.directory().placements().at(7)==moved&&host.directory().home(owner)==7);
    step("购入第二颗星球后离开家园，按原编号返家，核对地表、住宅与居民");
    const auto quote=services.planet_quote(player(),8);
    CHECK(quote&&services.buy_planet(player(),40,*quote)&&host.move_player(player(),target));
    const auto back=host.destination(1,host.directory().home(owner),0,owner);
    CHECK(back==home&&host.move_player(player(),*back));
    CHECK(services.building(cabin.id)==cabin&&services.settlement(7)==residents&&services.ground(7,130)==ground);
    CHECK(services.building(engine.id)==engine&&services.building(plant.id)==plant);

    step("拒绝撞击另一位星主的行星，拒绝把访客迁往没有登陆权的地表");
    const WorldServices::EngineeringRequest conflict{owner,7,engine.id,9,foreign};
    const auto before=host.save();
    CHECK(!services.preview_engineering(player(),conflict)&&before==host.save());
    CHECK(host.directory().owner(9)==pilot&&services.ship(21)->address==port);
    const WorldServices::EngineeringRequest merge{owner,7,engine.id,8,collision};
    CHECK(host.claim_planet(owner,8)&&host.directory().home(owner)==8&&host.directory().owner(7)==owner);
    CHECK(!services.preview_engineering(player(),merge));
    for(auto visitor:{guest,traveler})CHECK(services.delegate(player(),7,visitor,Action::land,true));
    const auto initial=services.preview_engineering(player(),merge);
    CHECK(initial&&host.move_player(host.online_players().at(traveler),home));
    CHECK(!services.start_engineering(player(),*initial));
    CHECK(services.delegate(player(),8,traveler,Action::land,true));
    CHECK(host.move_player(host.online_players().at(traveler),target));
    CHECK(!services.preview_engineering(player(),merge));
    CHECK(services.delegate(player(),8,traveler,Action::land,false));
    const auto leaving=host.online_players().at(traveler);
    CHECK(host.disconnect_player(leaving));
    const auto visitor_assets=host.capture_character(guest),offline_assets=host.capture_character(traveler);
    const auto route=services.voyage(captain(),21,target,1);
    CHECK(route&&route->itinerary.front().id==31);
    step("复核主动撞击的目标、能耗、家园、两名访客、背包物品与受影响航段");
    const auto encounter=services.encounters(merge);
    CHECK(encounter.size()==1&&encounter.front().planet==8&&encounter.front().progress==1);
    const auto preview=services.preview_engineering(player(),merge);
    CHECK(preview&&preview->energy==2&&preview->origin==moved);
    auto relocated=[&](Kind kind,uint64_t id){
        CHECK(std::ranges::count_if(preview->relocations,[&](const auto& row){
            return row.kind==kind&&row.id==id&&row.from==8&&row.to==7;
        })==1);
    };
    relocated(Kind::home,owner);
    relocated(Kind::instance,target.instance_id);
    relocated(Kind::route,31);
    for(auto visitor:{guest,traveler}){
        relocated(Kind::character,visitor);
        for(auto item:test::instances(host.capture_character(visitor)))relocated(Kind::inventory,item);
    }
    const auto join=services.start_engineering(player(),*preview);
    CHECK(join==preview);
    power(3,2);
    step("目标受保护时中止撞击，保留两星、居民、飞船、家园与全部能源");
    CHECK(services.safety(player(),8,true));
    const auto protected_save=host.save();
    CHECK(!services.advance_engineering(join->id)&&protected_save==host.save());
    CHECK(services.supply(engine.id)->available.energy==2&&services.safety(player(),8,false));
    step("从起航存档复现目标新建住宅，拒绝未安置的资产并核对存档不变");
    check_conflict(host,join->id,engine.id);

    step("完成撞击并拒绝重复结算，在线访客换场，离线访客在新地表获得安全落点");
    const auto assets=host.capture_character(owner);
    const auto old_guest=host.online_players().at(guest);
    const auto resource=host.surface_scene(target.instance_id).resources().front().id;
    CHECK(host.entity(resource)&&services.advance_engineering(join->id)&&!services.advance_engineering(join->id));
    CHECK(!host.entity(resource)&&!host.directory().instances().contains(target.instance_id));
    CHECK(!host.directory().planets().contains(8)&&host.directory().placements().at(7)==collision);
    CHECK(host.directory().home(owner)==7&&host.directory().owned_count(owner)==1);
    CHECK(services.engineering(join->id)->complete&&!services.supply(engine.id)->available.energy);
    CHECK(!host.disconnect_player(old_guest)&&host.online_players().at(guest).address==home);
    CHECK(host.login_address(login(traveler))==home&&host.connect_player(login(traveler)));
    const auto first=std::get<SurfacePose>(host.character_location(guest)->placement).pose;
    const auto second=std::get<SurfacePose>(host.character_location(traveler)->placement).pose;
    CHECK(first.p.x!=second.p.x||first.p.y!=second.p.y||first.p.z!=second.p.z);
    test::same_assets(visitor_assets,host.capture_character(guest));
    test::same_assets(offline_assets,host.capture_character(traveler));
    CHECK(!services.sail(captain(),*route,0,51));
    step("重启后重新登录并核对资产，原航线改接合并星，旧航行预览无效");
    auto restored=GameHost::restore(argv[1],host.save(),false);
    auto& loaded=restored->services();
    for(auto id:{owner,guest,traveler}){
        const auto player=restored->connect_player(login(id));
        CHECK(player&&player->address==home);
    }
    const auto driver=restored->connect_player(login(pilot));
    CHECK(driver&&driver->address==port&&!loaded.sail(*driver,*route,0,51));
    const auto redirected=loaded.voyage(*driver,21,home,1);
    CHECK(redirected&&redirected->itinerary.front().id==31&&redirected->route_revision>route->route_revision);
    CHECK(loaded.sail(*driver,*redirected,0,51)&&loaded.ship(21)->address==home);
    CHECK(restored->directory().home(owner)==7&&!restored->directory().planets().contains(8));
    CHECK(loaded.building(cabin.id)==cabin&&loaded.settlement(7)==residents&&loaded.ground(7,130)==ground);
    CHECK(loaded.engineering(join->id)==services.engineering(join->id)&&!loaded.advance_engineering(join->id));
    CHECK(!loaded.supply(engine.id)->available.energy&&loaded.access(guest,7,Action::land).allowed);
    test::same_assets(assets,restored->capture_character(owner));
    test::same_assets(visitor_assets,restored->capture_character(guest));
    test::same_assets(offline_assets,restored->capture_character(traveler));
}
