#pragma once
#include "nautilus/nautilus_api.h"
#include <chrono>
namespace nautilus {
// 统计最近一次 update；关闭时不读取时钟、不累计查询计数。
class Profiler {
public:
    enum Phase { action,movement,combat,npc,world,spatial,phase_count };
    void enabled(bool value) noexcept{if(enabled_!=value){enabled_=value;frame_={};}}
    bool enabled() const noexcept{return enabled_;}
    void begin(double input_ms) noexcept{frame_={};frame_.input_ms=input_ms;}
    void end(uint32_t steps,double backlog,double dropped) noexcept{
        frame_.steps=steps;frame_.backlog_ms=backlog;frame_.dropped_ms=dropped;
    }
    const nautilus_performance_state& frame()const noexcept{return frame_;}
    void query(size_t candidates,size_t full) noexcept{
        if(enabled_){++frame_.spatial_queries;frame_.spatial_candidates+=candidates;frame_.spatial_full_candidates+=full;}
    }
    void decision() noexcept{if(enabled_)++frame_.ai_decisions;}
    void perception() noexcept{if(enabled_)++frame_.ai_perceptions;}
    void rebuild() noexcept{if(enabled_)++frame_.obstacle_rebuilds;}
    struct Scope {
        Profiler& owner;Phase phase;bool on;
        std::chrono::steady_clock::time_point start;
        Scope(Profiler& p,Phase k):owner(p),phase(k),on(p.enabled_),start(on?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{}){}
        ~Scope(){if(on)owner.frame_.phase_ms[phase]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}
    };
private:
    bool enabled_=false;
    nautilus_performance_state frame_{};
};
}
