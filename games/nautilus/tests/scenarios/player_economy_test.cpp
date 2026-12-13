#include "scenario.hpp"
#include <algorithm>

using namespace nautilus;
using test::step;
using gamekit::mail::Attachment;
namespace {
constexpr InstanceAddress surface{1,11};
constexpr uint64_t seller=21,buyer=22,carrier=23,order_id=51,first=52,second=53;
constexpr auto herb="nautilus_spirit_herb";

uint32_t count(const GameHost& host,uint64_t id,std::string_view item=herb){
    uint32_t total=0;
    for(const auto& stack:host.capture_character(id).stacks)
        if(stack.definition_id==item)total+=stack.quantity;
    return total;
}

InstanceBinding login(GameHost& host,uint64_t id){
    const auto who=host.attach_player(id,id,surface);
    CHECK(who);
    return *who;
}

void balance(const GameHost& host,uint64_t frozen,uint64_t paid,uint64_t released=0){
    const auto payment=host.services().payment(order_id);
    CHECK(payment&&payment->frozen==frozen&&payment->delivered==paid&&payment->released==released);
    CHECK(payment->available==host.capture_character(buyer).gold&&payment->available==14+released);
    CHECK(host.capture_character(seller).gold==20+paid&&host.capture_character(carrier).gold==20);
    CHECK(frozen+paid+released==6&&host.services().order(order_id)->remaining==2-paid/3);
    CHECK(!count(host,carrier));
}
}

int main(int argc,char** argv){
    CHECK(argc==2);
    GameHost host(argv[1]);
    CHECK(host.create_universe(1,42)&&host.create_planet({7,42,1,false}));
    CHECK(host.place_planet(7,{1,2000})&&host.define_scene({1,SceneKind::surface,true}));
    CHECK(host.create_instance(11,1)&&host.mount_instance(11,{1,7}));
    for(auto id:{seller,carrier,buyer}){
        // 只有买家以单背包开局，初始物资、配方、工时和资金沿用正式配置。
        if(id==buyer)host.apply_section("items.inventory.defaults.bag_count","1",false);
        CHECK(host.create_player(id)&&host.create_character(id)&&host.assign_character_owner(id,id));
    }
    const auto a=login(host,seller),b=login(host,buyer),c=login(host,carrier);
    CHECK(host.claim_planet(seller,7));
    auto& world=host.services();
    step("卖方用初始木石建住宅、仓库、灵田和发电厂，安排居民并供应燃料和口粮");
    const auto build=[&](uint32_t kind,uint32_t cell){
        const auto plan=world.plan_build(a,130,kind,{cell},cell+1);
        CHECK(plan&&world.build(a,*plan));
        return plan->building.id;
    };
    const auto home=build(2,0),store=build(3,2),farm=build(4,4),plant=build(7,6);
    CHECK(world.move_in(a,100,home)&&world.start_shift(a,1,{{100,farm}}));
    CHECK(world.connect(a,0,{{store,farm,true,false,4},{plant,farm,true,false,0}}));
    CHECK(world.power_grid(a,1,plant,{{farm,{1,0,1},0,store}}));
    step("灵田消耗一粒种子，完成一个生产周期并领取两份灵草");
    CHECK(!count(host,seller)&&!count(host,buyer)&&count(host,seller,"nautilus_seed")==10);
    CHECK(world.start_job(a,farm)&&count(host,seller,"nautilus_seed")==9);
    CHECK(host.advance_time(1600)&&world.advance_job(farm,1));
    const auto product=world.jobs(farm)->jobs.front();
    CHECK(world.finish_job(a,farm,product.job_id,product.revision)&&count(host,seller)==2);
    step("买方冻结六枚金币，卖方委托第三人从灵田发货，拒绝超量、重复扣货与绕过运输直接交割");
    const WorldServices::Terms terms{order_id,buyer,seller,herb,2,3,3,1,1600,1620};
    CHECK(world.trade(b,a,terms)&&world.trade(b,a,terms));
    const auto goods=world.trade_goods();
    CHECK(std::ranges::find(goods,herb)!=goods.end()&&!world.trade_item_name(herb).empty());
    CHECK(world.orders_for(a).size()==1&&world.orders_for(b).size()==1&&world.orders_for(c).empty());
    CHECK(world.power_grid(a,2,plant,{{store,{0,0,2},0,farm}}));
    CHECK(!world.dispatch_order(a,b,order_id,first,1,1,store,2));
    CHECK(!world.dispatch_order(a,c,order_id,first,3,1,store,2));
    const auto shipment=world.dispatch_order(a,c,order_id,first,1,1,store,2);
    CHECK(shipment&&shipment->origin==farm&&shipment->destination==store&&shipment->load==1);
    const auto assigned=world.consignments(c);
    CHECK(assigned.size()==1&&assigned.front().shipment==*shipment&&assigned.front().seller_online);
    CHECK(world.consignments(a).empty()&&world.consignments(b).empty());
    CHECK(world.dispatch_order(a,c,order_id,first,1,1,store,2)==shipment);
    CHECK(!world.dispatch_order(a,c,order_id,first,2,1,store,2));
    CHECK(!world.fulfill(b,a,order_id,first,1,1)&&!world.fulfill(b,a,order_id,second,1,1));
    CHECK(!world.deliver_order(c,first)&&count(host,seller)==1&&world.order(order_id)->pending_delivery==first);
    balance(host,6,0);
    const auto transit=host.save();
    step("从在途检查点断开线路，恢复后等待重新到达。卖方掉线暂停结算，重连后在线直送一次");
    {
        auto online=GameHost::restore(argv[1],transit,false);
        const auto owner=login(*online,seller),recipient=login(*online,buyer),driver=login(*online,carrier);
        auto& service=online->services();
        CHECK(service.connect(owner,1,{})&&online->advance_time(shipment->arrival_tick));
        CHECK(!service.deliver_order(driver,first));
        CHECK(service.connect(owner,2,{{store,farm,true,false,4}})&&!service.deliver_order(driver,first));
        CHECK(online->disconnect_player(owner)&&online->advance_time(shipment->arrival_tick+1));
        CHECK(!service.deliver_order(driver,first));
        balance(*online,6,0);
        login(*online,seller);
        CHECK(service.deliver_order(driver,first));
        CHECK(service.deliver_order(driver,first)&&!service.claim_delivery(recipient,first));
        CHECK(count(*online,buyer)==1&&count(*online,seller)==1&&service.inbox(buyer).empty());
        balance(*online,3,3);
    }
    step("从同一检查点模拟逾期未签收，退货与退款各执行一次");
    {
        auto late=GameHost::restore(argv[1],transit,false);
        const auto owner=login(*late,seller),recipient=login(*late,buyer),driver=login(*late,carrier);
        auto& service=late->services();
        CHECK(late->advance_time(terms.due_at)&&!service.deliver_order(driver,first));
        CHECK(service.expire(recipient,owner,order_id,54)&&service.expire(recipient,owner,order_id,54));
        CHECK(service.order(order_id)->expired&&!service.deliver_order(driver,first));
        CHECK(service.consignments(driver).empty()&&service.parcels(recipient).empty());
        auto restored=GameHost::restore(argv[1],late->save(),false);
        CHECK(count(*restored,seller)==2&&!count(*restored,buyer));
        balance(*restored,0,0,6);
    }
    step("收货人与承运人离线，到达后拒绝旧绑定、冒领和普通签收，承运人重连重试只投递一封邮件");
    CHECK(host.disconnect_player(b)&&host.disconnect_player(c)&&host.advance_time(shipment->arrival_tick));
    CHECK(!host.unassign_character_owner(carrier)&&!host.unassign_character_owner(buyer));
    CHECK(!world.arrive(shipment->id)&&!world.deliver_order(c,first)&&!world.deliver_order(a,first));
    const auto driver=login(host,carrier);
    CHECK(world.orders_for(b).empty()&&world.consignments(c).empty()&&world.consignments(driver).size()==1);
    CHECK(world.deliver_order(driver,first)&&world.deliver_order(driver,first));
    CHECK(world.consignments(driver).empty()&&world.parcels(a).empty()&&world.parcels(driver).empty());
    CHECK(world.inbox(buyer).size()==1&&world.inbox(buyer).at(first)==Attachment::pending);
    CHECK(!count(host,buyer)&&count(host,seller)==1);
    balance(host,3,3);
    step("买家重连，第二批到达时背包已满，首次领取失败后保留两批附件");
    const auto recipient=login(host,buyer);
    const auto parcels=world.parcels(recipient);
    CHECK(world.parcels(b).empty()&&parcels.size()==1&&parcels.front().delivery==first);
    CHECK(parcels.front().order==order_id&&parcels.front().item==herb&&parcels.front().quantity==1);
    CHECK(world.power_grid(a,3,plant,{{store,{0,0,1},0,farm}}));
    const auto next=world.dispatch_order(a,driver,order_id,second,1,1,store,3);
    CHECK(next&&!count(host,seller));
    bool committed=false;
    CHECK(host.transact_asset(recipient,1,1,"stow",
          asset::Command{asset::Unequip{NAUTILUS_SLOT_MAIN_HAND,-1,UINT32_MAX}},committed)==NAUTILUS_OK&&committed);
    const auto slots=host.capture_character(buyer).stacks.size();
    host.apply_section("items.inventory.defaults.bag_slots",std::to_string(slots),false);
    CHECK(host.capture_character(buyer).bag_names.size()==1&&host.capture_character(buyer).bag_slots==slots);
    CHECK(host.advance_time(next->arrival_tick)&&world.deliver_order(driver,second));
    CHECK(!world.claim_delivery(recipient,first)&&!world.claim_delivery(driver,second));
    CHECK(!count(host,buyer)&&world.inbox(buyer).size()==2&&world.inbox(buyer).at(second)==Attachment::pending);
    balance(host,0,6);
    step("重启后承运人重试不再收款，买家穿上头盔腾格领取，两份灵草与六枚金币逐一核对");
    auto loaded=GameHost::restore(argv[1],host.save(),false);
    const auto owner=login(*loaded,seller),receiver=login(*loaded,buyer),courier=login(*loaded,carrier);
    auto& saved=loaded->services();
    CHECK(saved.deliver_order(courier,first)&&saved.deliver_order(courier,second));
    CHECK(!saved.claim_delivery(receiver,first)&&!saved.fulfill(receiver,owner,order_id,first,1,1));
    CHECK(saved.parcels(receiver).size()==2&&saved.parcels(owner).empty()&&saved.parcels(courier).empty());
    uint64_t helmet=0;
    for(const auto& stack:loaded->capture_character(buyer).stacks)
        if(stack.definition_id=="nautilus_helmet")helmet=stack.item_id;
    CHECK(helmet&&loaded->transact_asset(receiver,2,2,"helmet",
          asset::Command{asset::Equip{helmet,NAUTILUS_SLOT_HEAD}},committed)==NAUTILUS_OK&&committed);
    for(auto delivery:{first,second}){
        CHECK(saved.claim_delivery(receiver,delivery)&&!saved.claim_delivery(receiver,delivery));
        CHECK(saved.inbox(buyer).at(delivery)==Attachment::claimed);
    }
    auto final=GameHost::restore(argv[1],loaded->save(),false);
    const auto member=login(*final,buyer);
    CHECK(final->services().parcels(member).empty());
    CHECK(!final->services().claim_delivery(member,first)&&!final->services().claim_delivery(member,second));
    CHECK(count(*final,buyer)==2&&!count(*final,seller)&&final->services().order(order_id)->terms==terms);
    balance(*final,0,6);
}
