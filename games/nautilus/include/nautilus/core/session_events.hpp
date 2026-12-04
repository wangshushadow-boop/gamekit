#pragma once
#include "nautilus/nautilus_api.h"
#include <deque>
#include <span>
namespace nautilus {
// 有界会话通知：保留原消息和固定步事件顺序。
class SessionEvents {
public:
    void publish(uint64_t tick,uint32_t message){
        message_=message;
        if(events_.size()==128)events_.pop_front();
        events_.push_back({tick,message,0});
    }
    uint32_t message()const noexcept{return message_;}
    uint32_t read(std::span<nautilus_event> out){
        uint32_t written=0;
        while(written<out.size()&&!events_.empty()){out[written++]=events_.front();events_.pop_front();}
        return written;
    }
private:
    uint32_t message_=NAUTILUS_WELCOME;
    std::deque<nautilus_event> events_;
};
}
