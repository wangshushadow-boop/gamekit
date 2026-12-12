#pragma once
#include "wire.hpp"
#include <rtc/rtc.hpp>
#include <array>
#include <chrono>
#include <deque>
#include <mutex>

namespace nautilus::lan {
// WebRTC 回调只移交连接。认证、读包和所有世界写入均在模拟线程完成。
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
    std::shared_ptr<rtc::WebSocket> signal;
    std::shared_ptr<rtc::PeerConnection> pc;
    std::shared_ptr<rtc::DataChannel> control,motion;
    std::string ticket,credential;
    bool answered=false;
    std::optional<uint64_t> awaiting_frame;
    bool baseline_received=false;
    std::vector<uint8_t> fragments;
    uint32_t fragment_total=0;
};
}
