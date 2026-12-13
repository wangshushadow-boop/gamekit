#include "scenario.hpp"

using namespace nautilus;
using test::step;

namespace {
constexpr InstanceAddress home{1,11},cabin{1,12},space{1,13},station{1,14},mine{1,15};
constexpr uint64_t captain=21,mate=22,vessel=31,round_id=41;

uint32_t count(const CharacterData& character,std::string_view definition){
    uint32_t total=0;
    for(const auto& item:character.stacks)if(item.definition_id==definition)total+=item.quantity;
    return total;
}

void prepare(GameHost& host){
    CHECK(host.create_universe(1,42));
    CHECK(host.create_planet({7,42,1,false})&&host.place_planet(7,{1,2000}));
    CHECK(host.create_planet({8,42,1,false})&&host.place_planet(8,{1,5000}));
    auto scene=[&](InstanceAddress at,SceneKind kind,uint64_t planet){
        const auto id=at.instance_id;
        CHECK(host.define_scene({id,kind})&&host.create_instance(id,id)&&host.mount_instance(id,{1,planet}));
    };
    scene(home,SceneKind::interior,7);
    scene(cabin,SceneKind::interior,7);
    scene(space,SceneKind::space,0);
    scene(station,SceneKind::interior,0);
    scene(mine,SceneKind::surface,8);
    for(auto id:{captain,mate}){
        CHECK(host.create_player(id)&&host.create_character(id,nullptr,false)&&host.assign_character_owner(id,id));
    }
    CHECK(host.claim_planet(captain,7)&&host.directory().home(captain)==7);
    auto& services=host.services();
    CHECK(services.create_ship(vessel,cabin,2,{101,102}));
    CHECK(services.set_route(1,cabin,space,1,0)&&services.set_route(2,space,station,1,0));
    CHECK(services.set_route(3,station,mine,1,0)&&services.set_route(4,mine,space,1,0));
    CHECK(services.set_route(5,space,cabin,1,0));
    // 先把目标实例交给工作线程，暂不收取结果，确保首次出航在扣费后遇到整组交接失败。
    host.start_host(host.data_root(),nullptr,nullptr,1);
    CHECK(host.activate_instance(space)&&host.schedule_host()==1);
    for(auto id:{captain,mate})CHECK(host.attach_player(id,id,home));
}

void sail(GameHost& host,InstanceAddress destination,uint64_t request){
    auto& services=host.services();
    const auto driver=host.online_players().at(captain);
    const auto leg=services.voyage(driver,vessel,destination,1);
    CHECK(leg&&leg->cost==1&&leg->itinerary.size()==1);
    auto before=host.capture_character(captain);
    const auto passenger=host.capture_character(mate);
    CHECK(services.sail(driver,*leg,2,request)&&!services.sail(driver,*leg,2,request));
    const auto arrived=services.ship(vessel);
    CHECK(arrived&&arrived->address==destination&&arrived->seats==leg->ship.seats&&arrived->cargo==leg->ship.cargo);
    for(auto id:{captain,mate})CHECK(host.online_players().at(id).address==destination);
    --before.gold;
    test::same_assets(before,host.capture_character(captain));
    test::same_assets(passenger,host.capture_character(mate));
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    prepare(host);
    auto& services=host.services();
    auto pilot=[&]{return host.online_players().at(captain);};
    auto crew=[&]{return host.online_players().at(mate);};
    auto assets=[&]{return host.capture_character(captain);};
    const auto start=assets(),other=host.capture_character(mate);
    CHECK(!count(start,"nautilus_wood")&&!count(start,"nautilus_stone")&&!count(start,"nautilus_seed"));
    step("两人从家园住所进入船舱，分别占用驾驶位和乘员位");
    CHECK(host.move_player(pilot(),cabin)&&host.move_player(crew(),cabin));
    CHECK(services.board(pilot(),vessel,0,1,2)&&services.board(crew(),vessel,1,1,2));
    CHECK(!services.voyage(crew(),vessel,space,1));
    const auto leg=services.voyage(pilot(),vessel,space,1);
    CHECK(leg&&leg->ship.cargo.size()==2);
    step("货舱容量不足时拒绝起航，目标太空繁忙时退还航费并保留整船人货");
    CHECK(!services.sail(pilot(),*leg,1,51)&&services.ship(vessel)==leg->ship);
    CHECK(host.instance_busy(space.instance_id)&&!services.sail(pilot(),*leg,2,51));
    CHECK(pilot().address==cabin&&crew().address==cabin&&services.ship(vessel)==leg->ship);
    test::same_assets(start,assets());
    test::same_assets(other,host.capture_character(mate));
    CHECK(host.collect_host(true)==std::vector<uint64_t>{space.instance_id});
    step("乘员离线时拒绝起航，核对船位和资产后重连");
    CHECK(host.disconnect_player(crew())&&!services.sail(pilot(),*leg,2,51));
    CHECK(pilot().address==cabin&&host.character_location(mate)->address==cabin&&services.ship(vessel)==leg->ship);
    test::same_assets(start,assets());
    test::same_assets(other,host.capture_character(mate));
    CHECK(host.attach_player(mate,mate,cabin));

    step("同一航次重试，穿过太空、停靠空间站，接取勘探和木材取样委托");
    sail(host,space,51);
    sail(host,station,52);
    CHECK(services.disembark(pilot(),vessel));
    CHECK(services.accept_survey(pilot(),round_id,1,{"nautilus_seed",2},
                                 business::expedition::quests::Sample{"nautilus_wood",1}));
    CHECK(!services.deliver_sample(pilot(),round_id)&&!services.claim_survey(pilot(),round_id));
    CHECK(services.board(pilot(),vessel,0,1,2));
    sail(host,mine,53);
    CHECK(!host.directory().owner(8)&&services.disembark(pilot(),vessel));
    step("登陆无主星球采矿，重放采集回执只记录一次勘探，缺少样本时保留进度");
    auto gather=[&](uint64_t serial,uint32_t action,const char* name){
        bool committed=false;
        auto command=[&]{return host.transact_asset(pilot(),serial,serial,name,asset::Command{asset::Action{action}},committed);};
        CHECK(command()==NAUTILUS_OK&&committed&&command()==NAUTILUS_OK&&!committed);
    };
    gather(1,NAUTILUS_GATHER_STONE,"stone");
    const auto proof=services.survey(pilot(),NAUTILUS_FOUND_STONE);
    CHECK(proof&&proof->planet==8&&proof->character==captain&&count(assets(),"nautilus_stone")==1);
    const auto quest=services.quest(captain,round_id);
    CHECK(quest&&quest->progress==1&&!quest->completed&&quest->sample&&!quest->delivered);
    CHECK(!services.deliver_sample(pilot(),round_id)&&!services.claim_survey(pilot(),round_id));
    step("采木后交付一份样本，重试不能重复扣料或领奖，原矿保留");
    gather(2,NAUTILUS_GATHER_WOOD,"wood");
    CHECK(count(assets(),"nautilus_wood")==1&&!services.deliver_sample(crew(),round_id));
    CHECK(services.deliver_sample(pilot(),round_id)&&!services.deliver_sample(pilot(),round_id));
    CHECK(services.quest(captain,round_id)->completed&&!services.quest(captain,round_id)->claimed);
    CHECK(services.claim_survey(pilot(),round_id)&&!services.claim_survey(pilot(),round_id));
    CHECK(!count(assets(),"nautilus_wood")&&count(assets(),"nautilus_stone")==1&&count(assets(),"nautilus_seed")==2);

    step("整船返航，从船舱回到住所，已交样本无法再次交割，订单到期退回冻结货款");
    CHECK(services.board(pilot(),vessel,0,1,2));
    sail(host,space,54);
    sail(host,cabin,55);
    CHECK(services.disembark(pilot(),vessel)&&services.disembark(crew(),vessel));
    CHECK(host.move_player(pilot(),home)&&host.move_player(crew(),home));
    CHECK(services.trade(crew(),pilot(),{61,mate,captain,"nautilus_wood",1,2,2,1,1,2}));
    CHECK(!services.fulfill(crew(),pilot(),61,62,1,1)&&services.order(61)->remaining==1);
    CHECK(host.advance_time(2)&&services.expire(crew(),pilot(),61,63));
    test::same_assets(other,host.capture_character(mate));
    CHECK(assets().gold==start.gold-5);

    step("卖出原矿一份，核对五段航费、两份种子奖励和七枚金币收入");
    CHECK(services.trade(crew(),pilot(),{64,mate,captain,"nautilus_stone",1,7,7,1,2,12}));
    CHECK(services.fulfill(crew(),pilot(),64,65,1,1));
    const auto seller=assets(),buyer=host.capture_character(mate);
    CHECK(!count(seller,"nautilus_stone")&&count(buyer,"nautilus_stone")==1);
    CHECK(seller.gold==start.gold-5+7&&buyer.gold==other.gold-7&&count(seller,"nautilus_seed")==2);

    step("重载核对停泊、发现、任务和成交记录，重试交样、领奖和交割不改变双方资产");
    auto next=GameHost::restore(argv[1],host.save(),false);
    auto& loaded=next->services();
    CHECK(loaded.ship(vessel)==services.ship(vessel)&&loaded.discovery(proof->fact_id)==proof);
    const auto a=next->attach_player(captain,captain,home),b=next->attach_player(mate,mate,home);
    CHECK(a&&b&&loaded.quest(captain,round_id)->claimed&&loaded.quest(captain,round_id)->delivered);
    CHECK(!loaded.deliver_sample(*a,round_id)&&!loaded.claim_survey(*a,round_id));
    CHECK(loaded.fulfill(*b,*a,64,65,1,1)&&loaded.order(64)->remaining==0);
    test::same_assets(seller,next->capture_character(captain));
    test::same_assets(buyer,next->capture_character(mate));
}
