#include "scenario.hpp"

using namespace nautilus;
using test::step;

namespace {
constexpr uint64_t owner=11,agent=12,planet=7;
constexpr InstanceAddress surface{1,11};
using Block=business::industry::production::Block;
using Care=WorldServices::CareAction;
using Action=WorldServices::Action;

uint32_t count(const CharacterData& character,std::string_view definition){
    uint32_t total=0;
    for(const auto& item:character.stacks)if(item.definition_id==definition)total+=item.quantity;
    return total;
}

void check_staff(const GameHost& host,const std::vector<WorldServices::Job>& jobs){
    const auto town=host.services().settlement(planet);
    CHECK(town&&town->stats.residents==2&&town->stats.employed==2&&town->assignments==jobs);
    const auto& scene=host.surface_scene(surface.instance_id);
    std::vector<WorldServices::Job> workers;
    for(const auto& order:scene.npc_orders()){
        if(order.duty!=business::civilization::npc::Duty::work)continue;
        CHECK(order.round==town->period&&scene.npc_entities(order).size()==1);
        workers.push_back({order.id,order.target});
    }
    CHECK(workers==jobs);
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({planet,42,1,false}));
    CHECK(host.place_planet(planet,{1,2000})&&host.define_scene({1,SceneKind::surface,true}));
    CHECK(host.create_instance(surface.instance_id,1)&&host.mount_instance(surface.instance_id,{1,planet}));
    // 仅此世界采用单包容量，物资和装备仍按正式初始清单发放。
    host.apply_section("items.inventory.defaults.bag_count","1",false);
    for(auto id:{owner,agent})
        CHECK(host.create_player(id)&&host.create_character(id,nullptr,id==owner)&&host.assign_character_owner(id,id));
    auto& city=host.services();
    CHECK(host.claim_planet(owner,planet));
    const auto a=host.attach_player(owner,owner,surface);
    CHECK(a&&city.delegate(*a,planet,agent,Action::land,true));
    const auto b=host.attach_player(agent,agent,surface);
    CHECK(b&&host.select_local_view(owner));
    const auto original=host.capture_character(owner);
    const auto buyer_gold=host.capture_character(agent).gold;
    CHECK(original.bag_names.size()==1&&count(original,"nautilus_seed")==10);

    step("建两间小屋、仓库、电厂、两块灵田和丹炉，每间小屋只能入住一人");
    auto build=[&](uint32_t kind,uint32_t cell){
        const auto draft=city.plan_build(*a,130,kind,{cell},cell+1);
        CHECK(draft&&city.build(*a,*draft));
        return draft->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4),plant=build(7,6);
    const auto cabin=build(2,48),field=build(4,50),furnace=build(5,52);
    CHECK(!city.move_in(*a,100,store)&&city.move_in(*a,100,home));
    CHECK(!city.move_in(*a,101,home)&&!city.move_in(*a,100,cabin)&&city.move_in(*a,101,cabin));

    step("缺灵草时丹炉拒绝排产，同一居民不能兼两岗，未上岗时灵田停工");
    const auto before=host.capture_character(owner);
    Block reason{};
    CHECK(!city.start_job(*a,furnace,0,0,&reason)&&reason==Block::materials&&!city.jobs(furnace));
    CHECK(!city.start_shift(*a,1,{{100,farm},{100,field}}));
    CHECK(!city.start_shift(*a,1,{{100,farm},{101,farm}}));
    test::same_assets(before,host.capture_character(owner));
    const auto first=city.start_job(*a,farm);
    CHECK(first&&city.start_shift(*a,1,{})&&host.advance_time(50)&&city.advance_job(farm,1));
    CHECK(city.jobs(farm)->block==Block::workforce);

    step("先断电再让运力不足，两班均不计生产工时，重试不多扣口粮或燃料");
    const std::vector<WorldServices::Job> staff{{100,farm},{101,field}};
    const std::vector<WorldServices::Demand> demand{{farm,{1,0,2},0,store}};
    for(uint64_t period:{2u,3u}){
        std::vector<WorldServices::Link> links{{store,farm,true,false,1}};
        if(period==3)links.push_back({plant,store,true,false,0});
        CHECK(city.connect(*a,period-2,links));
        CHECK(city.start_shift(*a,period,staff)&&!city.start_shift(*a,period,staff));
        CHECK(city.power_grid(*a,period,plant,demand)&&!city.power_grid(*a,period,plant,demand));
        CHECK(host.advance_time(period*50)&&city.advance_job(farm,period)&&!city.advance_job(farm,period));
        CHECK(city.jobs(farm)->block==(period==2?Block::power:Block::freight));
        CHECK(!city.jobs(farm)->work_ms);
    }
    step("恢复仓站线路，向丹炉发车，两名居民到岗，核对两份种子、六份口粮和三份燃料");
    const auto second=city.start_job(*a,field);
    CHECK(second&&city.connect(*a,2,{{plant,store,true,false,0},{store,farm,true,false,1},
                                     {store,field,true,false,1},{store,furnace,false,false,1}}));
    CHECK(city.start_shift(*a,4,staff)&&city.power_grid(*a,4,plant,{{farm,{1,0,1},0,store},
          {field,{1,0,1},0,store},{furnace,{0,0,1},0,store}}));
    check_staff(host,staff);
    const auto truck=city.dispatch(*a,furnace,4,1);
    CHECK(truck&&!city.arrive(truck->id));
    const auto paid=host.capture_character(owner);
    CHECK(count(paid,"nautilus_seed")==8&&count(paid,"nautilus_berry")==4);
    CHECK(count(paid,"nautilus_wood")+3==count(before,"nautilus_wood"));
    CHECK(!count(paid,"nautilus_spirit_herb")&&paid.gold==original.gold);
    // 将负重限制设为实际背负重量，强制走真实入包失败和之后腾出空间的流程。
    const auto weight=host.local_surface().player_inventory().state.bag_weight_g;
    host.apply_section("items.inventory.defaults.bag_weight_g",std::to_string(weight),false);
    const auto packed=host.capture_character(owner);

    step("委托须同时具备生产授权和建设权限，星主在线时不能代管，离线后只准推进已批准的班次");
    CHECK(city.delegate(*a,planet,agent,Action::build,true));
    CHECK(city.authorize_care(*a,planet,agent,Care::production,34000));
    CHECK(!city.manage_job(*b,farm,4)&&host.disconnect_player(*a)&&!host.disconnect_player(*a));
    CHECK(host.advance_time(151)&&city.arrive(truck->id)==truck&&!city.arrive(truck->id));
    CHECK(host.advance_time(1651)&&!city.advance_job(farm,4)&&!city.manage_job(*b,farm,5));
    CHECK(city.manage_job(*b,farm,4)&&!city.manage_job(*b,farm,4));
    CHECK(!city.finish_job(*b,farm,first->job_id,first->revision)&&!city.start_job(*b,field));
    CHECK(city.jobs(farm)->work_ms==30000&&!city.jobs(field)->work_ms);

    step("服务器重启，过期委托被拒绝，星主重连只补算第二块田，逐单核对成本和产出");
    auto next=GameHost::restore(argv[1],host.save(),false);
    auto& resumed=next->services();
    const auto helper=next->attach_player(agent,agent,surface);
    CHECK(helper&&!resumed.manage_job(*helper,farm,4)&&next->advance_time(1751));
    CHECK(!resumed.manage_job(*helper,field,4)&&!resumed.jobs(field)->work_ms);
    const auto back=next->attach_player(owner,owner,surface);
    CHECK(back&&!resumed.offline_report(*a));
    const auto report=resumed.offline_report(*back);
    const std::vector<uint64_t> pending{first->job_id,second->job_id};
    CHECK(report&&report->pending_jobs==pending&&report->shifts.size()==2&&report->delegations.empty());
    CHECK(report->work_ms==60000&&report->energy==2&&report->freight==2);
    for(size_t i=0;i<2;++i){
        const auto& shift=report->shifts[i];
        CHECK(shift.agent==(i==0?agent:0)&&shift.facility==staff[i].facility&&shift.period==4);
        CHECK(shift.completed.size()==1&&shift.completed.front().job==pending[i]);
        const auto& receipt=shift.completed.front();
        CHECK(receipt.input.item=="nautilus_seed"&&receipt.input.quantity==1);
        CHECK(receipt.output.item=="nautilus_spirit_herb"&&receipt.output.quantity==2);
        CHECK(!resumed.advance_job(shift.facility,4)&&resumed.jobs(shift.facility)->work_ms==30000);
        CHECK(!resumed.supply(shift.facility)->available.energy&&!resumed.supply(shift.facility)->available.freight);
    }
    test::same_assets(packed,next->capture_character(owner));
    step("背包满时两单都保留，重启后出售一块石料腾出空间，每单只能领取一次");
    CHECK(!resumed.finish_job(*back,farm,first->job_id,first->revision,false,&reason)&&reason==Block::storage);
    auto final=GameHost::restore(argv[1],next->save(),false);
    auto& saved=final->services();
    const auto seller=final->attach_player(owner,owner,surface),buyer=final->attach_player(agent,agent,surface);
    CHECK(seller&&buyer&&saved.offline_report(*seller)==report);
    CHECK(saved.jobs(farm)==resumed.jobs(farm)&&saved.jobs(field)==resumed.jobs(field));
    test::same_assets(packed,final->capture_character(owner));
    auto sell=[&](uint64_t id,const char* item,uint32_t quantity,uint64_t price){
        CHECK(saved.trade(*buyer,*seller,{id,agent,owner,item,quantity,price,price,1,1751,1760}));
        CHECK(saved.fulfill(*buyer,*seller,id,id+1,quantity,1)&&!saved.order(id)->remaining);
    };
    sell(80,"nautilus_stone",1,1);
    for(size_t i=0;i<2;++i){
        const auto job=i==0?first:second;
        CHECK(saved.finish_job(*seller,staff[i].facility,job->job_id,job->revision,false,&reason)&&reason==Block::none);
        CHECK(!saved.finish_job(*seller,staff[i].facility,job->job_id,job->revision));
    }
    CHECK(count(final->capture_character(owner),"nautilus_spirit_herb")==4);
    step("卖出两株灵草，核对双方钱货，下一次重连无新增工时、产出或待领作业");
    sell(82,"nautilus_spirit_herb",2,3);
    const auto sales=final->capture_character(owner),purchase=final->capture_character(agent);
    CHECK(sales.gold==original.gold+7&&purchase.gold==buyer_gold-7);
    CHECK(count(sales,"nautilus_spirit_herb")==2&&count(purchase,"nautilus_spirit_herb")==2);
    CHECK(final->disconnect_player(*seller)&&final->advance_time(1800));
    auto reload=GameHost::restore(argv[1],final->save(),false);
    const auto again=reload->attach_player(owner,owner,surface);
    CHECK(again&&reload->services().order(82)->remaining==0);
    const auto stone=reload->services().payment(80),herbs=reload->services().payment(82);
    CHECK(stone&&herbs&&stone->delivered==1&&herbs->delivered==6&&!stone->frozen&&!herbs->frozen);
    CHECK(herbs->available==purchase.gold);
    const auto last=reload->services().offline_report(*again);
    CHECK(last&&last->pending_jobs.empty()&&last->shifts.empty()&&!last->work_ms&&!last->energy&&!last->freight);
    test::same_assets(sales,reload->capture_character(owner));
    test::same_assets(purchase,reload->capture_character(agent));
}
