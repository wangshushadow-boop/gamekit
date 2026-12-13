#pragma once
#include "wire.hpp"
#include <rtc/rtc.hpp>
#include <array>
#include <chrono>
#include <deque>
#include <mutex>

namespace nautilus::lan {
// WebRTC 回调只移交连接。认证、读包和场景消息投递均在宿主线程完成。
class RtcListener {
public:
    RtcListener(const char* address, int port);
    ~RtcListener();
    std::shared_ptr<rtc::WebSocket> accept();
private:
    struct Pending {std::mutex mutex; std::deque<std::shared_ptr<rtc::WebSocket>> sockets;};
    std::shared_ptr<Pending> pending_;
    rtc::WebSocketServer server_;
};

struct RtcWire {
    explicit RtcWire(std::shared_ptr<rtc::WebSocket> ws):signal(std::move(ws)){}
    bool negotiate(const std::array<std::string,2>& tickets, const char* address);
    bool open() const { return control && control->isOpen() && motion && motion->isOpen(); }
    void frame(const std::vector<uint8_t>& raw);
    // 只统计游戏通道实际提交的载荷，含分片头，不计信令。
    uint64_t* tx_bytes=nullptr;
    void send(rtc::DataChannel& channel,const flatbuffers::FlatBufferBuilder& packet){
        channel.send(reinterpret_cast<const std::byte*>(packet.GetBufferPointer()),packet.GetSize());
        if(tx_bytes)*tx_bytes+=packet.GetSize();
    }
    std::shared_ptr<rtc::WebSocket> signal;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> control,motion;
    std::string ticket,credential;
    bool answered=false;
};
}
