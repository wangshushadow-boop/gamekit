#include "scenario.hpp"
#include "nautilus/planet_geometry.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include <cmath>
#include <numeric>

using namespace nautilus;
using test::step;

namespace {
constexpr uint64_t owner=11,visitor=12,planet=8;
constexpr InstanceAddress home{1,71},site{1,81};
constexpr uint32_t region=130;
using Action=WorldServices::Action;

uint32_t count(const GameHost& host,std::string_view definition){
    uint32_t total=0;
    for(const auto& item:host.capture_character(owner).stacks)
        if(item.definition_id==definition)total+=item.quantity;
    return total;
}

void prepare(GameHost& host){
    CHECK(host.create_universe(1,42)&&host.define_scene({1,SceneKind::surface,true}));
    for(auto id:{7u,8u}){
        CHECK(host.create_planet({id,42,1,false})&&host.place_planet(id,{1,2000*int64_t(id)}));
        CHECK(host.create_instance(id*10+1,1)&&host.mount_instance(id*10+1,{1,id}));
    }
    for(auto id:{owner,visitor})CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    CHECK(host.claim_planet(owner,7));
    const auto a=host.attach_player(owner,owner,home);
    CHECK(a&&host.services().delegate(*a,7,visitor,Action::land,true)&&host.attach_player(visitor,visitor,home));
    const auto physics=host.enable_native_physics();
    CHECK(physics==NAUTILUS_OK||physics==NAUTILUS_DENIED);
}

void visit(GameHost& host,InstanceAddress destination){
    for(auto player:{owner,visitor}){
        const auto from=host.online_players().at(player);
        CHECK(host.move_player(from,destination));
        CHECK(host.online_players().at(player).address==destination);
    }
}

void check_surface(GameHost& host,const WorldServices::GroundView& ground){
    const auto& scene=host.surface_scene(site.instance_id);
    CHECK(host.services().ground(planet,region)==ground);
    // 和球面碰撞使用同一组经纬采样，地块首行跳过北极。
    const auto lake=terrain_direction(2,4),peak=terrain_direction(0,6);
    CHECK(terrain_surface(scene.terrain(),lake)==NAUTILUS_WATER);
    auto probe=[&](Vec3 up,uint32_t cell){
        const auto hit=ray_terrain_distance(scale(up,scene.radius()+50),scale(up,-1),60,scene.radius(),
            [&](Vec3 p){return terrain_height(scene.terrain(),scene.radius(),p);});
        CHECK(hit&&std::abs(50-*hit-ground.heights_cm[cell]/100.)<.002);
    };
    probe(lake,26);
    probe(peak,40);
    CHECK(!host.services().passable(planet,region,26)&&host.services().passable(planet,region,40));
}

WorldServices::GroundView terraform(GameHost& host){
    auto& services=host.services();
    const auto a=host.online_players().at(owner),b=host.online_players().at(visitor);
    const auto old=services.plan_build(a,region,2,{0},1);
    CHECK(old&&!services.plan_build(b,region,2,{0},1));
    const auto baseline=host.surface_scene(site.instance_id).physics_scene_revision();
    const auto before=host.capture_character(owner);
    const auto stones=count(host,"nautilus_stone");
    // 从两格干地开挖六立方米，北侧水域沿高差流入库区；堆山另补三份石料。
    WorldServices::Edits edits;
    edits.terrain={{{1,3,2,1},-300},{{0,5,1,1},900}};
    CHECK(!services.preview(b,region,edits));
    const auto risk=services.preview(a,region,edits);
    CHECK(risk&&risk->downstream_risk&&!services.terraform(a,*risk));
    test::same_assets(before,host.capture_character(owner));
    edits.accept_downstream=true;
    const auto plan=services.preview(a,region,edits);
    CHECK(plan&&plan->materials==3&&plan->before.passable(26)&&plan->before.volumes_m3[18]>0);
    CHECK(!services.terraform(b,*plan)&&services.terraform(a,*plan));
    const auto& ground=plan->after;
    CHECK(ground.volumes_m3[26]>0&&ground.volumes_m3[18]<plan->before.volumes_m3[18]);
    auto volume=[](const auto& v){return std::accumulate(v.begin(),v.end(),0.);};
    CHECK(std::abs(volume(ground.volumes_m3)-volume(plan->before.volumes_m3))<1e-9);
    CHECK(ground.heights_cm[26]==plan->before.heights_cm[26]-300&&ground.heights_cm[40]==plan->before.heights_cm[40]+900);
    CHECK(host.surface_scene(site.instance_id).physics_scene_revision()>baseline);
    CHECK(count(host,"nautilus_stone")==stones-3);
    check_surface(host,ground);
    step("重交地形方案、旧建筑预览和水下选址均被拒绝，石料只扣三份");
    const auto after=host.capture_character(owner);
    CHECK(!services.terraform(a,*plan)&&!services.build(a,*old)&&!services.plan_build(a,region,2,{26},25));
    test::same_assets(after,host.capture_character(owner));
    return ground;
}

void work(GameHost& host,uint64_t generator,uint64_t store,uint64_t facility,uint64_t resident,
          uint64_t period,uint64_t until){
    auto& services=host.services();
    const auto a=host.online_players().at(owner);
    const auto wood=count(host,"nautilus_wood"),food=count(host,"nautilus_berry");
    const std::vector<WorldServices::Demand> demand{{facility,{1,0,1},1,store}};
    CHECK(services.start_shift(a,period,{{resident,facility}}));
    const auto& scene=host.surface_scene(site.instance_id);
    const auto orders=scene.npc_orders();
    CHECK(orders.size()==1&&orders.front().duty==business::civilization::npc::Duty::work);
    const auto& order=orders.front();
    CHECK(order.id==resident&&order.round==period&&order.target==facility&&scene.npc_entities(order).size()==1);
    CHECK(order.region_id==region&&order.entrance==services.building(facility)->entrance);
    CHECK(!services.power_grid(a,period,store,demand)&&services.power_grid(a,period,generator,demand));
    CHECK(!services.power_grid(a,period,generator,demand)&&!services.start_shift(a,period,{{resident,facility}}));
    CHECK(count(host,"nautilus_wood")==wood-1&&count(host,"nautilus_berry")==food-1);
    CHECK(services.supply(facility)->available.energy==1&&services.supply(facility)->available.freight==1);
    CHECK(host.advance_time(until)&&services.advance_job(facility,period)&&!services.advance_job(facility,period));
    CHECK(!services.supply(facility)->available.energy&&!services.supply(facility)->available.freight);
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    prepare(host);
    auto& services=host.services();
    auto player=[&]{return host.online_players().at(owner);};
    auto guest=[&]{return host.online_players().at(visitor);};
    step("在旧家园搭长椅，向商店出售四枚浆果，收入十二金币");
    const auto bench=services.plan_build(player(),region,1,{0},1);
    CHECK(bench&&services.build(player(),*bench));
    const auto initial=host.capture_character(owner).gold;
    for(uint64_t i=1;i<=4;++i){
        bool committed=false;
        CHECK(host.transact_asset(player(),i,i,"sell",asset::Command{asset::Action{NAUTILUS_SELL_BERRY}},committed)==NAUTILUS_OK&&committed);
    }
    const auto funds=host.capture_character(owner).gold;
    CHECK(funds==initial+12&&count(host,"nautilus_berry")==6);
    step("两人同时取得报价，成交者支付十金币并保留旧星，落选者资产不变");
    const auto first=services.planet_quote(player(),planet),second=services.planet_quote(guest(),planet);
    const auto other=host.capture_character(visitor);
    CHECK(first&&second&&first->amount==10&&second->amount==first->amount&&first->revision==second->revision);
    CHECK(services.buy_planet(player(),51,*first)&&!services.buy_planet(guest(),52,*second));
    CHECK(host.directory().owner(planet)==owner&&host.directory().owner(7)==owner&&host.directory().home(owner)==7);
    CHECK(host.capture_character(owner).gold==funds-first->amount);
    test::same_assets(other,host.capture_character(visitor));
    CHECK(!services.access(visitor,planet,Action::land).allowed);
    CHECK(services.delegate(player(),planet,visitor,Action::land,true)&&services.access(visitor,planet,Action::land).allowed);
    step("授权同行者登陆，两人到场，星主确认下游风险后挖库引水、堆高九米山峰");
    visit(host,site);
    const auto ground=terraform(host);

    auto build=[&](uint32_t type,uint32_t cell){
        const auto draft=services.plan_build(player(),region,type,{cell},cell+1);
        CHECK(draft&&services.build(player(),*draft)&&services.building(draft->building.id)==draft->building);
        CHECK(!services.passable(planet,region,cell)&&services.passable(planet,region,cell+1));
        return draft->building.id;
    };
    step("先搭小屋、仓库、发电厂和加工设施，金属砖块不足时不能建砖混住宅");
    const auto cabin=build(2,0),store=build(3,2),generator=build(7,4);
    const auto smelter=build(10,50),kiln=build(11,52);
    CHECK(!count(host,"nautilus_metal")&&!count(host,"nautilus_brick"));
    const auto house=services.plan_build(player(),region,9,{6},7);
    CHECK(house&&!services.build(player(),*house)&&!services.building(house->building.id));
    CHECK(services.move_in(player(),100,cabin));
    std::vector<WorldServices::Link> grid{{generator,store,true,false,0},{store,smelter,true,false,1},{store,kiln,true,false,1}};
    CHECK(services.connect(player(),0,grid));
    step("居民分班加工六份石料，投入燃料和口粮，各领三份金属和砖块");
    const auto stone=count(host,"nautilus_stone");
    auto process=[&](uint64_t facility,uint64_t period){
        const auto job=services.start_job(player(),facility);
        CHECK(job);
        work(host,generator,store,facility,100,period,250*period);
        CHECK(services.finish_job(player(),facility,job->job_id,job->revision));
        CHECK(!services.finish_job(player(),facility,job->job_id,job->revision));
    };
    process(smelter,1);
    process(kiln,2);
    CHECK(count(host,"nautilus_stone")==stone-6&&count(host,"nautilus_metal")==3&&count(host,"nautilus_brick")==3);
    step("建砖混住宅与军工厂，复核地基、占地、出入口，禁止掏空住宅地基");
    const auto residence=build(9,6),factory=build(8,48);
    CHECK(!count(host,"nautilus_metal")&&!count(host,"nautilus_brick"));
    CHECK(services.move_in(player(),101,residence)&&ground.supports(6,services.building(residence)->base_cm));
    CHECK(!services.plan_build(player(),region,2,{6},7)&&!services.plan_build(player(),region,2,{49},41));
    WorldServices::Edits undermine;
    undermine.terrain={{{6,0,1,1},-100}};
    CHECK(!services.preview(player(),region,undermine)&&services.ground(planet,region)==ground);
    grid.push_back({store,factory,true,false,1});
    CHECK(services.connect(player(),1,grid));
    step("军工厂接入供电与运力，补给箱生产至一半，禁止访客操作和提前领取");
    CHECK(!services.start_job(guest(),factory));
    const auto job=services.start_job(player(),factory);
    CHECK(job);
    work(host,generator,store,factory,101,3,750);
    const auto halfway=services.jobs(factory);
    CHECK(halfway&&halfway->work_ms==5000&&job->remaining_ms(halfway->work_ms)==5000);
    CHECK(!services.finish_job(player(),factory,job->job_id,job->revision));
    const auto assets=host.capture_character(owner);
    step("两人返回旧家园核对长椅，再访新星核对水库、山峰、设施和工时");
    visit(host,home);
    CHECK(services.building(bench->building.id)==bench->building);
    visit(host,site);
    check_surface(host,ground);
    CHECK(services.jobs(factory)==halfway);
    step("重启后两人重连，重放购星回执不再扣款，恢复排班并领出唯一补给箱");
    auto next=GameHost::restore(argv[1],host.save(),false);
    auto& loaded=next->services();
    const auto a=next->attach_player(owner,owner,site),b=next->attach_player(visitor,visitor,site);
    CHECK(a&&b&&loaded.buy_planet(*a,51,*first)&&!loaded.buy_planet(*b,52,*second));
    CHECK(next->directory().owner(planet)==owner&&next->directory().home(owner)==7);
    test::same_assets(assets,next->capture_character(owner));
    test::same_assets(other,next->capture_character(visitor));
    check_surface(*next,ground);
    for(auto id:{bench->building.id,cabin,store,generator,smelter,kiln,residence,factory})
        CHECK(loaded.building(id)&&loaded.building(id)==services.building(id));
    CHECK(loaded.jobs(factory)==halfway&&loaded.settlement(planet)==services.settlement(planet));
    CHECK(loaded.supply(factory)==services.supply(factory)&&!loaded.advance_job(factory,3));
    work(*next,generator,store,factory,101,4,1000);
    CHECK(loaded.finish_job(*a,factory,job->job_id,job->revision)&&!loaded.finish_job(*a,factory,job->job_id,job->revision));
    CHECK(count(*next,"nautilus_supply_crate")==1&&loaded.jobs(factory)->jobs.empty());
}
