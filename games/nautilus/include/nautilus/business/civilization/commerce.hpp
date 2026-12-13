#pragma once

#include "gamekit/contract/contract.hpp"
#include "nautilus/business/civilization/payments.hpp"
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace nautilus::business::civilization::commerce {

// 宿主确认双方角色与商品。卖方先报价，单价单位为金币，交付窗口为 [issued_at,due_at)。
struct Terms {
    uint64_t order_id,buyer,seller;
    std::string item;
    uint32_t quantity;
    uint64_t ask,bid,revision,issued_at,due_at;
    bool operator==(const Terms&)const=default;
};

struct OrderView {
    Terms terms;
    uint32_t remaining;
    bool expired;
};

using Transfer=std::function<bool(const std::string&,uint32_t,const payments::PaymentPlan&)>;

class Service {
public:
    // 订单编号同时作为冻结编号。各计划只写候选服务，宿主与钱包、物资一并发布。
    std::optional<payments::PaymentPlan> plan_order(const Terms&,payments::Service&,
        uint64_t buyer_gold,uint64_t seller_gold);
    // transfer 原子交割双方钱货。重试只返原回执，拒绝时不推进合同或结算。
    std::optional<payments::PaymentPlan> plan_fulfillment(uint64_t order_id,uint64_t delivery_id,
        uint32_t quantity,uint64_t revision,uint64_t now,payments::Service&,
        uint64_t buyer_gold,uint64_t seller_gold,const Transfer& transfer);
    std::optional<payments::PaymentPlan> plan_expiry(uint64_t order_id,uint64_t request_id,
        uint64_t now,payments::Service&,uint64_t buyer_gold,uint64_t seller_gold);

    std::optional<OrderView> order_view(uint64_t order_id)const;
    bool valid_for(const payments::Service&,const std::function<bool(const std::string&)>& valid_item)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Order {
        Terms terms;
        gamekit::contract::Contract contract;
        uint64_t release_id=0;
    };
    std::map<uint64_t,Order> orders_;
};

} // namespace nautilus::business::civilization::commerce
