#include "native_connection.hpp"
#include <netinet/tcp.h>
#include <sys/random.h>
#include <unistd.h>
#include <cerrno>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace nautilus::lan {
using namespace std::chrono_literals;
FileDescriptor::~FileDescriptor() { if (fd_ >= 0) close(fd_); }

NativeListener::NativeListener(const char* ip, int port, bool datagrams)
    : tcp_(socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0)) {
    const int on = 1;
    setsockopt(tcp_.get(), SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (port < 1 || port > 65535 || inet_pton(AF_INET, ip, &address.sin_addr) != 1 ||
        bind(tcp_.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) || listen(tcp_.get(), SOMAXCONN))
        throw std::runtime_error("无法监听指定 IPv4 地址和端口");
    if (datagrams) {
        udp_ = FileDescriptor(socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0));
        if (udp_.get() < 0 || bind(udp_.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)))
            throw std::runtime_error("无法监听移动数据报端口");
    }
}

FileDescriptor NativeListener::accept_client() const {
    FileDescriptor fd(accept4(tcp_.get(), nullptr, nullptr, SOCK_NONBLOCK));
    if (fd.get() >= 0) {
        const int on = 1;
        setsockopt(fd.get(), IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    }
    return fd;
}

std::string ticket(){
    unsigned char bytes[16];
    if(getrandom(bytes,sizeof(bytes),0)!=sizeof(bytes))throw std::runtime_error("getrandom");
    std::ostringstream out;
    for(auto b:bytes)out<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(b);
    return out.str();
}


bool NativeConnection::poll(const std::function<size_t(std::string_view)>& line_limit,
                            const std::function<bool(const std::string&)>& handle) {
    if (Clock::now() - last > 10s) return false;
    char buf[4096];
    auto n = recv(socket.get(), buf, sizeof(buf), 0);
    if (n < 0) return errno == EAGAIN || errno == EINTR;
    if (!n) return false;
    input.append(buf, n);
    for (;;) {
        auto pos = input.find('\n');
        const size_t limit = line_limit(input);
        if (pos == std::string::npos) return input.size() <= limit;
        if (pos > limit || ++requests > 32) return false;
        auto line = input.substr(0, pos);
        input.erase(0, pos + 1);
        if (!handle(line)) return false;
        last = Clock::now();
    }
}

bool NativeConnection::flush() {
    if (output.empty()) return true;
    if (Clock::now() - sent > 5s) return false;
    auto n = send(socket.get(), output.data(), output.size(), MSG_NOSIGNAL);
    if (n < 0) return errno == EAGAIN || errno == EINTR;
    output.erase(0, n);
    return true;
}
}
