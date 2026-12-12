#pragma once
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace gamekit::simulation {
// 每轮创建一份预算。宿主传入从本轮开始到当前的累计耗时。
class Budget {
public:
    Budget(uint32_t count,double limit_ms):remaining_(count),limit_ms_(limit_ms){
        if(!std::isfinite(limit_ms)||limit_ms<0)
            throw std::invalid_argument("时间预算必须为有限非负毫秒数");
    }

    bool admit(double elapsed_ms,bool overdue) noexcept {
        if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return false;
        if(!overdue&&(!remaining_||(limit_ms_>0&&elapsed_ms>=limit_ms_)))return false;
        // 逾期任务可突破软限制，有剩余额度时仍占用一次。
        if(remaining_)--remaining_;
        return true;
    }

private:
    uint32_t remaining_;
    double limit_ms_;
};
}
