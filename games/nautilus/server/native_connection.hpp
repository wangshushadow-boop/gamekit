#pragma once
#include <arpa/inet.h>
#include <chrono>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace nautilus::lan {
using Clock = std::chrono::steady_clock;

class FileDescriptor {
public:
    explicit FileDescriptor(int fd = -1) noexcept : fd_(fd) {}
    ~FileDescriptor();
    FileDescriptor(FileDescriptor&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    FileDescriptor& operator=(FileDescriptor&& other) noexcept {
        std::swap(fd_, other.fd_);
        return *this;
    }
    int get() const noexcept { return fd_; }
private:
    int fd_;
};

class NativeListener {
public:
    NativeListener(const char* ip, int port, bool datagrams);
    FileDescriptor accept_client() const;
    int udp() const noexcept { return udp_.get(); }
private:
    FileDescriptor tcp_, udp_;
};

struct NativeConnection {
    explicit NativeConnection(FileDescriptor socket) : socket(std::move(socket)) {}
    FileDescriptor socket;
    std::string input, output;
    Clock::time_point last = Clock::now(), sent = last;
    unsigned requests = 0;
    bool poll(const std::function<size_t(std::string_view)>& line_limit,
              const std::function<bool(const std::string&)>& handle);
    bool flush();
};
std::string ticket();
}
