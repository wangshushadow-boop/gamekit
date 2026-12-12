#pragma once
#include <algorithm>
#include <array>
#include <limits>
#include <type_traits>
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

enum class Admission : uint8_t { reject, start, interrupt, buffer };
// 装备、目标与时钟等事实由权威角色提取；同一值对象也可在客户端的预测标签上求值。
struct CommandGate {
    Policy policy{};
    Admission permitted=Admission::reject,blocked=Admission::reject;
    Tags reject_tags=0;
    Tags occupied_tags=0;
    uint32_t cancel_action=0;
    double available=0.,cost=0.;
    static bool affordable(double available,double amount) noexcept{return available+1e-6>=amount;}
    static Admission conflict_result(bool cancel,Admission fallback) noexcept{return cancel?Admission::interrupt:fallback;}
    Admission decide(Tags tags,Tags pending=0,uint32_t cancellations=0,double spent=0.) const noexcept{
        if(!std::isfinite(available)||!std::isfinite(cost)||!std::isfinite(spent)||cost<0||spent<0)return Admission::reject;
        if((tags|pending)&reject_tags)return Admission::reject;
        if(!policy.permits(tags|pending))return blocked;
        auto result=permitted;
        if(result==Admission::start||result==Admission::interrupt){
            if(pending&occupied_tags)result=conflict_result((cancellations&cancel_action)!=0,blocked);
            if((result==Admission::start||result==Admission::interrupt)&&cost>0.&&!affordable(available-spent,cost))return Admission::reject;
        }
        return result;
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
        if(std::isfinite(elapsed)&&elapsed>=0&&std::isfinite(window.end_s)&&window.begin_s>=0&&
           elapsed+epsilon>=window.begin_s&&elapsed+epsilon<window.end_s)mask|=window.mask;
    return mask;
}

// 单个动作时钟。多组互斥由 Groups 统一管理。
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
        return !active()&&serial_!=UINT64_MAX&&id!=0&&std::isfinite(duration)&&duration>epsilon&&policy.permits(tags);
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

// 组号由宿主映射。每组一个时钟和一个缓存，互斥关系对称且不可自指。
template<class Intent,std::size_t N> class Groups {
    static_assert(N>0&&N<=64);
    static_assert(std::is_nothrow_move_assignable_v<Intent>&&std::is_nothrow_move_constructible_v<Intent>);
public:
    // 分组时钟只允许推进、结束或回退当前实例，启动和整组恢复必须经过互斥校验。
    struct Channel;
    class Clock final : private Timeline {
        friend class Groups;
        friend struct Channel;
        Clock& operator=(const Clock&)=default;
        Clock& operator=(Clock&&)=default;
    public:
        Clock()=default;
        Clock(const Clock&)=default;
        Clock(Clock&&)=default;
        using Timeline::snapshot;
        using Timeline::active;
        using Timeline::id;
        using Timeline::serial;
        using Timeline::duration;
        using Timeline::elapsed;
        using Timeline::remaining;
        using Timeline::progress;
        using Timeline::complete;
        using Timeline::advance;
        using Timeline::cancel;
        using Timeline::finish;
        bool rewind(Timeline::Snapshot point)noexcept{
            return active()&&point.id==id()&&point.serial==serial()&&point.duration==duration()
                &&point.elapsed<=elapsed()&&restore(point);
        }
    };
private:
    struct Slot;
public:
    struct Channel {
        Clock timeline;
        PriorityBuffer<Intent> buffer;
        void reset() noexcept{timeline.cancel();buffer.clear();}
        Channel()=default;
        Channel(const Channel&)=default;
        Channel(Channel&&)=default;
    private:
        friend struct Slot;
        Channel& operator=(const Channel&)=default;
        Channel& operator=(Channel&&)=default;
    };
    struct SlotSnapshot {
        Timeline::Snapshot timeline;
        Tags grants=0;
        std::optional<typename PriorityBuffer<Intent>::Entry> buffered;
    };
    using Snapshot=std::array<SlotSnapshot,N>;
    bool exclude(std::size_t a,std::size_t b,bool enabled=true)noexcept{
        if(a>=N||b>=N||a==b)return false;
        if(enabled){
            if(active(a)&&active(b))return false;
            conflicts_[a]|=bit(b);conflicts_[b]|=bit(a);
        }else{
            conflicts_[a]&=~bit(b);conflicts_[b]&=~bit(a);
        }
        return true;
    }
    bool exclusive(std::size_t a,std::size_t b)const noexcept{
        return a<N&&b<N&&(conflicts_[a]&bit(b));
    }
    bool occupied_elsewhere(std::size_t group)const noexcept{
        if(group>=N)return true;
        for(std::size_t j=0;j<N;++j)if(exclusive(group,j)&&active(j))return true;
        return false;
    }
    Channel& channel(std::size_t group){return slots_.at(group).controller;}
    const Channel& channel(std::size_t group)const{return slots_.at(group).controller;}
    bool can_start(std::size_t group,ActionId id,double duration,const Policy& policy,Tags tags)const noexcept{
        return !occupied_elsewhere(group)&&slots_[group].controller.timeline.can_start(id,duration,policy,tags);
    }
    bool start(std::size_t group,ActionId id,double duration,const Policy& policy,Tags tags,Tags grants=0)noexcept{
        if(occupied_elsewhere(group))return false;
        auto& slot=slots_[group];
        if(!slot.controller.timeline.start(id,duration,policy,tags))return false;
        slot.grants=grants;
        return true;
    }
    Tags granted_tags()const noexcept{
        Tags result=0;
        for(const auto& slot:slots_){
            const auto& t=slot.controller.timeline;
            if(t.active()&&!t.complete())result|=slot.grants;
        }
        return result;
    }
    Snapshot snapshot()const{
        Snapshot result{};
        for(std::size_t i=0;i<N;++i){
            const auto& slot=slots_[i];
            auto& row=result[i];
            row.timeline=slot.controller.timeline.snapshot();
            if(row.timeline.id)row.grants=slot.grants;
            if(auto entry=slot.controller.buffer.peek())row.buffered=*entry;
        }
        return result;
    }
    // 全组预检后再发布，配置由宿主预先设置，失败时保留原时钟与意图。
    bool restore(const Snapshot& data){
        std::array<Slot,N> next{};
        uint64_t occupied=0;
        for(std::size_t i=0;i<N;++i){
            auto& slot=next[i];const auto& row=data[i];
            if(!slot.controller.timeline.restore(row.timeline))return false;
            if(row.timeline.id){
                if(conflicts_[i]&occupied)return false;
                occupied|=bit(i);
            }else if(row.grants)return false;
            slot.grants=row.grants;
            if(row.buffered)slot.controller.buffer.offer(row.buffered->payload,row.buffered->priority);
        }
        slots_=std::move(next);
        return true;
    }
    void reset()noexcept{
        for(auto& slot:slots_){slot.controller.reset();slot.grants=0;}
    }
private:
    struct Slot{Channel controller;Tags grants=0;};
    static constexpr uint64_t bit(std::size_t i){return uint64_t{1}<<i;}
    bool active(std::size_t i)const noexcept{return slots_[i].controller.timeline.active();}
    std::array<Slot,N> slots_{};
    std::array<uint64_t,N> conflicts_{};
};
}
