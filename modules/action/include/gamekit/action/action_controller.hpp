#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace gamekit::action {
using ActionId=uint32_t;
using Tags=uint64_t;
using Priority=uint32_t;
inline constexpr double epsilon=1e-9;

// 标签名称和位分配由具体游戏定义；模块不认识攻击、跳跃或任何引擎。
struct Policy {
    Priority priority=0;
    Tags required_tags=0,blocked_tags=0;
    [[nodiscard]] bool permits(Tags context) const noexcept {
        return (context&required_tags)==required_tags&&(context&blocked_tags)==0;
    }
};

// 取消窗口采用秒制，左闭右开；业务可将归一化进度换算为秒。
struct CancelWindow {
    uint32_t mask=0;
    double begin_s=0,end_s=0;
};
[[nodiscard]] inline uint32_t cancel_mask(double elapsed,std::span<const CancelWindow> windows) noexcept {
    uint32_t mask=0;
    for(const auto& window:windows)
        if(elapsed+epsilon>=window.begin_s&&elapsed+epsilon<window.end_s)mask|=window.mask;
    return mask;
}

// 一个互斥组的权威动作时钟。可独立实例化多个组，业务负责跨组约束。
// 完成后保留终点，直至 finish()；这样最后一个固定步仍能提交完整位移和命中。
class Timeline {
public:
    struct Snapshot {ActionId id=0;uint64_t serial=0;double duration=0,elapsed=0;};
    Snapshot snapshot()const noexcept{return {id_,serial_,duration_,elapsed_};}
    // 恢复同一动作实例的权威时钟，不通过 start() 重新生成序号。
    bool restore(Snapshot s)noexcept{
        if(!std::isfinite(s.duration)||!std::isfinite(s.elapsed)||s.elapsed<0||
           (s.id?(s.serial==0||s.duration<=epsilon||s.elapsed>s.duration):(s.duration!=0||s.elapsed!=0)))return false;
        id_=s.id;serial_=s.serial;duration_=s.duration;elapsed_=s.elapsed;return true;
    }
    [[nodiscard]] bool active() const noexcept{return id_!=0;}
    [[nodiscard]] ActionId id() const noexcept{return id_;}
    [[nodiscard]] uint64_t serial() const noexcept{return serial_;}
    [[nodiscard]] double duration() const noexcept{return duration_;}
    [[nodiscard]] double elapsed() const noexcept{return elapsed_;}
    [[nodiscard]] double remaining() const noexcept{return std::max(0.,duration_-elapsed_);}
    [[nodiscard]] double progress() const noexcept{return active()?std::clamp(elapsed_/duration_,0.,1.):0.;}
    [[nodiscard]] bool complete() const noexcept{return active()&&remaining()<=epsilon;}
    [[nodiscard]] bool can_start(ActionId id,double duration,const Policy& policy,Tags tags) const noexcept{
        return !active()&&id!=0&&std::isfinite(duration)&&duration>epsilon&&policy.permits(tags);
    }
    bool start(ActionId id,double duration,const Policy& policy,Tags tags) noexcept{
        if(!can_start(id,duration,policy,tags))return false;
        id_=id;duration_=duration;elapsed_=0;++serial_;return true;
    }
    // paused 用于等待业务条件（例如移动至目标），不会独立消耗动作时钟。
    void advance(double dt,bool paused=false) noexcept{
        if(!active()||paused||!std::isfinite(dt)||dt<=0)return;
        elapsed_=elapsed_+dt>=duration_-epsilon?duration_:elapsed_+dt;
    }
    bool finish() noexcept{
        if(!complete())return false;
        cancel();return true;
    }
    void cancel() noexcept{id_=0;duration_=elapsed_=0;}
private:
    ActionId id_=0;
    uint64_t serial_=0;
    double duration_=0,elapsed_=0;
};

// 唯一待执行槽：更高优先级替换，等优先级保留第一次请求。
// Payload 是游戏自己的意图值（目标、方向等），不在模块内解释。
template<class Payload> class PriorityBuffer {
public:
    struct Entry{Payload payload;Priority priority;};
    [[nodiscard]] const Entry* peek() const noexcept{return entry_?&*entry_:nullptr;}
    [[nodiscard]] bool empty() const noexcept{return !entry_;}
    bool offer(Payload payload,Priority priority){
        if(entry_&&entry_->priority>=priority)return false;
        entry_=Entry{std::move(payload),priority};return true;
    }
    std::optional<Payload> take(){
        if(!entry_)return {};
        auto value=std::move(entry_->payload);entry_.reset();return value;
    }
    void clear() noexcept{entry_.reset();}
private:
    std::optional<Entry> entry_;
};

template<class Intent> struct Controller {
    Timeline timeline;
    PriorityBuffer<Intent> buffer;
    void reset() noexcept{timeline.cancel();buffer.clear();}
};
}
