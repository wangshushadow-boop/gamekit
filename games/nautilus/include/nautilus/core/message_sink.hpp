#pragma once
#include <cstdint>
namespace nautilus {
// 业务系统只发布消息，不持有 Game 或界面对象。
struct MessageSink {
    void* user=nullptr;
    void (*publish)(void*,uint32_t)=nullptr;
    void say(uint32_t message)const{if(publish)publish(user,message);}
};
}
