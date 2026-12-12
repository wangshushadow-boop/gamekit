#pragma once
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace nautilus::lan {
// 可靠通道最多一个待确认帧。旅行时可丢弃未发送帧，已发送帧仍需消费旧确认。
// 不同场景可能拥有相同 tick，旧确认不能解锁新场景的运动增量。
class SceneFrames {
public:
    bool busy()const noexcept{return awaiting_.has_value();}
    bool baseline_received()const noexcept{return baseline_;}
    const auto& pending()const noexcept{return bytes_;}
    void prepare(uint64_t tick,uint64_t epoch,std::vector<uint8_t> bytes){
        if(busy()||bytes.empty())throw std::logic_error("场景快照未就绪或仍在等待确认");
        bytes_=std::move(bytes);
        awaiting_=Frame{tick,epoch};
    }
    void sent()noexcept{bytes_.clear();}
    void travel()noexcept{
        baseline_=false;
        if(!bytes_.empty()){bytes_.clear();awaiting_.reset();}
    }
    bool acknowledge(uint64_t tick,uint64_t epoch)noexcept{
        if(!awaiting_||!bytes_.empty()||tick!=awaiting_->tick)return false;
        baseline_=epoch==awaiting_->epoch;
        awaiting_.reset();
        return true;
    }
private:
    struct Frame {uint64_t tick,epoch;};
    std::optional<Frame> awaiting_;
    std::vector<uint8_t> bytes_;
    bool baseline_=false;
};
}
