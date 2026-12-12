#pragma once
#include "nautilus/core/timing.hpp"
#include "native_connection.hpp"
#include <algorithm>
#include <array>
#include <csignal>
#include <iostream>
#include <thread>

namespace nautilus::lan {
extern volatile std::sig_atomic_t stopping;
inline std::array<std::string, 2> issue_tickets() {
    std::array<std::string, 2> codes{ticket(), ticket()};
    std::cout << "OWNER " << codes[0] << "\nGUEST " << codes[1] << std::endl;
    return codes;
}

// 两种场景共用固定步节奏，挂起后最多补五步。
template<class Poll, class Step>
void run_loop(Poll poll, Step step) {
    using namespace std::chrono_literals;
    constexpr auto interval=std::chrono::milliseconds(simulation_step_ms);
    auto next = Clock::now();
    while (!stopping) {
        poll();
        const auto now = Clock::now();
        if (now >= next) {
            next = std::max(next, now - 4*interval) + interval;
            step(now);
        }
        std::this_thread::sleep_until(std::min(next, Clock::now() + 3ms));
    }
}
}
