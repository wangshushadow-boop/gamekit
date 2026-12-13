#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace YAML {class Node;}

namespace nautilus::business::civilization::payments {

enum class Purpose {trade,planet,city,research};
enum class Operation {payment,freeze,delivery,release,refund};

// 付款和收款均使用角色编号，收款方为零表示系统收费。金额单位为金币。
struct Quote {
    uint64_t payer,payee,amount,revision,subject=0;
    Purpose purpose=Purpose::trade;
    bool operator==(const Quote&)const=default;
};

struct PaymentPlan {
    uint64_t request_id;
    Operation operation;
    Quote quote;
    uint64_t source,amount;
    uint64_t payer_before,payee_before,payer_after=0,payee_after=0;
    bool replayed=false;
};

struct PaymentView {
    Quote quote;
    uint64_t available,frozen,delivered,released,refunded;
};

class Service {
public:
    // 在候选服务上记账。宿主复核余额后连同资产一起发布，重放只返回原回执。
    std::optional<PaymentPlan> plan_payment(uint64_t id,Quote submitted,Quote current,
        uint64_t payer_gold,std::optional<uint64_t> payee_gold={});
    std::optional<PaymentPlan> plan_freeze(uint64_t id,Quote submitted,Quote current,
        uint64_t payer_gold,std::optional<uint64_t> payee_gold={});
    // 交割与物资使用同一交付编号。取消和超时只退未交割余款。
    std::optional<PaymentPlan> plan_delivery(uint64_t delivery_id,uint64_t freeze_id,uint64_t amount,
        uint64_t payer_gold,std::optional<uint64_t> payee_gold={});
    std::optional<PaymentPlan> plan_release(uint64_t id,uint64_t freeze_id,
        uint64_t payer_gold,std::optional<uint64_t> payee_gold={});
    std::optional<PaymentPlan> plan_refund(uint64_t id,uint64_t payment_or_delivery_id,uint64_t amount,
        uint64_t payer_gold,std::optional<uint64_t> payee_gold={});

    std::optional<PaymentPlan> receipt(uint64_t id)const;
    std::optional<PaymentView> payment_view(uint64_t id,uint64_t payer_gold)const;
    bool valid_for(const std::function<bool(uint64_t)>& valid_character)const;
    bool references(uint64_t character)const;
    YAML::Node save()const;
    bool restore(const YAML::Node&);

private:
    struct Entry {
        PaymentPlan plan;
        uint64_t frozen=0,delivered=0,released=0,refunded=0;
    };
    std::optional<PaymentPlan> post(PaymentPlan,const Quote* current,std::optional<uint64_t> payee_gold);
    std::map<uint64_t,Entry> entries_;
    std::vector<uint64_t> order_;
};

} // namespace nautilus::business::civilization::payments
