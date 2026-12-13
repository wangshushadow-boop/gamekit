#include "nautilus/business/civilization/payments.hpp"
#include "nautilus/rules/nautilus_config.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus::business::civilization::payments;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto gold=nautilus::load_game_config(argv[1]).player_gold;
    CHECK(gold>=10);
    Service service;
    Quote planet{1,0,10,3,42,Purpose::planet};
    CHECK(!service.plan_payment(0,planet,planet,gold));
    CHECK(!service.plan_payment(1,planet,planet,gold,1));
    for(Quote invalid: {Quote{0,2,1,1},Quote{1,1,1,1},Quote{1,2,0,1},Quote{1,2,1,0}})
        CHECK(!service.plan_payment(1,invalid,invalid,gold,0));
    auto stale=planet;
    --stale.revision;
    CHECK(!service.plan_payment(1,stale,planet,gold));
    CHECK(!service.plan_payment(1,planet,planet,9)&&!service.receipt(1));
    Service candidate=service;
    const auto paid=candidate.plan_payment(1,planet,planet,gold);
    CHECK(paid&&!paid->replayed&&paid->payer_after==gold-10&&!service.receipt(1));
    service=std::move(candidate);
    CHECK(service.plan_payment(1,planet,stale,0)->replayed);
    auto city=planet;
    city.purpose=Purpose::city;
    CHECK(!service.plan_payment(1,city,city,gold)&&!service.plan_freeze(1,planet,planet,gold));
    CHECK(service.plan_payment(2,city,city,10)->payer_after==0);
    CHECK(!service.plan_refund(3,2,10,UINT64_MAX));
    CHECK(service.plan_refund(3,2,10,0)->payer_after==10&&!service.plan_refund(4,2,1,10));
    CHECK(service.references(1)&&!service.references(0)&&!service.references(2));

    Quote trade{1,2,12,5,35};
    CHECK(!service.plan_payment(8,trade,trade,20));
    CHECK(!service.plan_payment(8,trade,trade,20,UINT64_MAX));
    const auto transfer=service.plan_payment(8,trade,trade,20,8);
    CHECK(transfer&&transfer->payer_after==8&&transfer->payee_after==20);
    CHECK(!service.valid_for([](uint64_t id){return id==1;})&&service.references(2));
    CHECK(service.valid_for([](uint64_t id){return id==1||id==2;}));
    CHECK(!service.plan_freeze(7,trade,trade,11,8));
    const auto hold=service.plan_freeze(7,trade,trade,20,8);
    CHECK(hold&&hold->payer_after==8&&hold->payee_after==8);
    CHECK(!service.plan_delivery(10,8,1,8,8)&&!service.plan_delivery(10,7,13,8,8));
    const auto batch=service.plan_delivery(10,7,3,8,8);
    CHECK(batch&&batch->payer_after==8&&batch->payee_after==11);
    CHECK(!service.plan_delivery(10,7,2,8,11)&&!service.plan_delivery(11,7,1,8,UINT64_MAX));

    const auto saved=YAML::Dump(service.save());
    Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&YAML::Dump(restored.save())==saved);
    const auto retry=restored.plan_delivery(10,7,3,8,11);
    CHECK(retry&&retry->replayed&&retry->payee_before==8&&retry->payee_after==11);
    CHECK(restored.plan_delivery(11,7,4,8,11)->payee_after==15);
    const auto view=restored.payment_view(7,8);
    CHECK(view&&view->frozen==5&&view->delivered==7&&view->available==8);
    CHECK(restored.plan_release(12,7,8,15)->payer_after==13);
    CHECK(restored.plan_release(12,7,13,15)->replayed&&!restored.plan_release(13,7,13,15));
    CHECK(!restored.plan_delivery(13,7,1,13,15)&&!restored.plan_refund(13,7,1,13,15));
    CHECK(!restored.plan_refund(13,10,4,13,15)&&!restored.plan_refund(13,10,2,13,1));
    const auto refund=restored.plan_refund(13,10,2,13,15);
    CHECK(refund&&refund->payer_after==15&&refund->payee_after==13);
    CHECK(!restored.plan_refund(14,10,2,15,13)&&restored.payment_view(7,15)->refunded==2);
    CHECK(service.restore(restored.save())&&service.plan_refund(13,10,2,15,13)->replayed);
    CHECK(service.payment_view(7,15)->released==5);

    Service full;
    CHECK(full.plan_freeze(1,trade,trade,12,0)->payer_after==0);
    CHECK(full.plan_delivery(2,1,12,0,0)->payee_after==12);
    CHECK(!full.plan_delivery(3,1,1,0,12)&&!full.plan_release(3,1,0,12));
    CHECK(full.payment_view(1,0)->frozen==0&&full.payment_view(1,0)->delivered==12);

    auto bad=YAML::Load(saved);
    bad[0]["payer_after"]=gold;
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad.push_back(bad[0]);
    CHECK(!service.restore(bad));
    bad=YAML::Load(saved);
    bad[bad.size()-1]["source"]=8;
    CHECK(!service.restore(bad)&&YAML::Dump(service.save())==YAML::Dump(restored.save()));
}
