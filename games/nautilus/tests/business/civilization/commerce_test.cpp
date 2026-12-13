#include "nautilus/business/civilization/commerce.hpp"
#include <cstdlib>
#include <iostream>
#include <yaml-cpp/yaml.h>

using namespace nautilus::business::civilization;
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)

int main(int argc,char** argv){
    CHECK(argc==2);
    const auto config=YAML::LoadFile(std::string(argv[1])+"/config/trade.yaml")["economy"];
    const auto initial=config["defaults"]["player_gold"].as<uint64_t>();
    const auto item=config["shop"]["quotes"][0]["item_definition_id"].as<std::string>();
    const auto valid_item=[&](const std::string& id){return id==item;};
    commerce::Service market;
    payments::Service ledger;
    const commerce::Terms terms{10,1,2,item,4,3,5,7,100,120};
    auto invalid=terms;
    invalid.bid=2;
    CHECK(!market.plan_order(invalid,ledger,initial,0));
    invalid=terms;
    invalid.buyer=2;
    CHECK(!market.plan_order(invalid,ledger,initial,0));
    invalid=terms;
    invalid.bid=INT64_MAX;
    CHECK(!market.plan_order(invalid,ledger,initial,0));
    CHECK(!market.plan_order(terms,ledger,11,0)&&!market.order_view(10)&&!ledger.receipt(10));

    const auto frozen=market.plan_order(terms,ledger,initial,0);
    CHECK(frozen&&frozen->amount==12&&frozen->payer_after==initial-12);
    CHECK(market.plan_order(terms,ledger,0,0)->replayed);
    invalid=terms;
    invalid.item+="x";
    CHECK(!market.plan_order(invalid,ledger,initial,0));
    uint64_t buyer=frozen->payer_after,seller=0;
    uint32_t stock=4,received=0,calls=0,capacity=0;
    const auto deliver=[&](uint64_t id,uint32_t quantity,uint64_t now,uint64_t revision=7){
        return market.plan_fulfillment(10,id,quantity,revision,now,ledger,buyer,seller,
            [&](const std::string& name,uint32_t count,const payments::PaymentPlan& plan){
                ++calls;
                CHECK(name==item&&count==quantity&&plan.amount==quantity*3);
                if(count>stock||count>capacity-received)return false;
                stock-=count;
                received+=count;
                buyer=plan.payer_after;
                seller=plan.payee_after;
                return true;
            });
    };
    CHECK(!deliver(11,2,99)&&!deliver(11,2,101,6)&&!deliver(11,5,101));
    CHECK(!deliver(11,2,120)&&!deliver(10,2,101)&&!calls);
    CHECK(!deliver(11,2,101)&&calls==1&&!ledger.receipt(11)&&market.order_view(10)->remaining==4);
    capacity=4;
    CHECK(deliver(11,2,101)&&seller==6&&stock==2&&received==2&&calls==2);
    CHECK(buyer+seller+ledger.payment_view(10,buyer)->frozen==initial);
    CHECK(!deliver(11,1,102)&&!deliver(12,3,102)&&!deliver(12,1,100)&&calls==2);
    CHECK(!market.plan_expiry(10,12,119,ledger,buyer,seller));

    const auto saved=YAML::Dump(market.save());
    commerce::Service restored;
    CHECK(restored.restore(YAML::Load(saved))&&YAML::Dump(restored.save())==saved);
    CHECK(restored.valid_for(ledger,valid_item)&&!restored.valid_for({},valid_item));
    CHECK(!restored.valid_for(ledger,[](const auto&){return false;}));
    auto pending=ledger;
    auto bad=market.save();
    bad[0]["deliveries"][0]["quantity"]=5;
    CHECK(!restored.restore(bad)&&YAML::Dump(restored.save())==saved);
    bad=market.save();
    bad[0]["deliveries"][0]["quantity"]=1;
    CHECK(restored.restore(bad)&&!restored.valid_for(ledger,valid_item));
    CHECK(market.restore(YAML::Load(saved))&&ledger.restore(YAML::Load(YAML::Dump(ledger.save()))));
    CHECK(deliver(12,2,119)&&stock==0&&received==4&&buyer+seller==initial);
    CHECK(!market.order_view(10)->remaining&&!market.plan_expiry(10,13,120,ledger,buyer,seller));
    auto replay=deliver(11,2,125);
    CHECK(replay&&replay->replayed&&replay->payee_after==6&&seller==12&&calls==3);
    CHECK(market.valid_for(ledger,valid_item)&&!market.valid_for(pending,valid_item));

    // 恢复到部分交割后，超时只退未交付的两件。
    CHECK(market.restore(YAML::Load(saved)));
    ledger=pending;
    seller=6;
    const auto release=market.plan_expiry(10,13,120,ledger,buyer,seller);
    CHECK(release&&release->amount==6&&release->payer_after+seller==initial);
    CHECK(market.plan_expiry(10,13,123,ledger,buyer,seller)->replayed);
    CHECK(!market.plan_expiry(10,14,123,ledger,buyer,seller));
    CHECK(market.restore(market.save())&&market.valid_for(ledger,valid_item));
    CHECK(market.order_view(10)->expired&&market.order_view(10)->remaining==2);
    CHECK(!deliver(12,2,119)&&deliver(11,2,123)->replayed&&calls==3);
}
