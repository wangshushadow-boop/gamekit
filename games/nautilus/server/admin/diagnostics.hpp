#pragma once
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>
#include <string_view>

namespace nautilus::lan {
inline bool development_mode(){
    const auto* flag=std::getenv("NAUTILUS_DEV");
    return flag&&std::string_view(flag)=="1";
}

// 仅宿主线程累积。事件使用固定说明和数字编号，不拼接请求、凭证或异常原文。
class Diagnostics {
    using Clock=std::chrono::steady_clock;
    const Clock::time_point start_=Clock::now();
    Clock::time_point pending_{};
    uint64_t ticks_=0;
    double step_ms_=0,peak_ms_=0;
    std::deque<std::string> events_;

    auto uptime()const{
        return std::chrono::duration_cast<std::chrono::seconds>(Clock::now()-start_).count();
    }
public:
    uint64_t rx_bytes=0,tx_bytes=0;
    void event(const std::string& text){
        events_.push_front("+"+std::to_string(uptime())+"s  "+text);
        if(events_.size()>50)events_.pop_back();
    }
    void scheduled(Clock::time_point now){
        ++ticks_;
        // 慢场景跨轮时保留最早调度时刻，直到所有场景交回写权。
        if(pending_==Clock::time_point{})pending_=now;
    }
    void collected(){
        if(pending_==Clock::time_point{})return;
        step_ms_=std::chrono::duration<double,std::milli>(Clock::now()-pending_).count();
        peak_ms_=std::max(peak_ms_,step_ms_);
        pending_={};
    }
    YAML::Node snapshot(size_t players,size_t connections,size_t instances,double save_ms)const{
        YAML::Node out;
        out["players"]=players;
        out["connections"]=connections;
        out["instances"]=instances;
        out["uptime_s"]=uptime();
        out["ticks"]=ticks_;
        out["step_ms"]=step_ms_;
        out["peak_ms"]=peak_ms_;
        out["save_ms"]=save_ms;
        out["rx_bytes"]=rx_bytes;
        out["tx_bytes"]=tx_bytes;
        out["events"]=YAML::Node(YAML::NodeType::Sequence);
        for(const auto& entry:events_)out["events"].push_back(entry);
        return out;
    }
};
}
