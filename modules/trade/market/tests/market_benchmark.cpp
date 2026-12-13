#include "gamekit/market/market.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::market;
    using Clock = std::chrono::steady_clock;
    constexpr int pairs = 500;
    std::array<double, 100> samples{};
    for (auto& elapsed : samples) {
        OrderBook book;
        std::int64_t volume = 0;
        const auto start = Clock::now();
        for (int i = 0; i < pairs; ++i) {
            if (!book.place(1, Side::sell, 10 + i % 10, 2)
                || !book.place(2, Side::buy, 20 + i % 10, 1)) return 1;
        }
        for (int i = 0; i < pairs; ++i) {
            if (book.match([&](const Trade& trade) {
                volume += trade.quantity;
                return true;
            }) != MatchResult::filled) return 1;
        }
        elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        if (volume != pairs || book.capture().orders.size() != pairs / 2) return 1;
    }
    std::sort(samples.begin(), samples.end());
    std::cout << "rounds=" << samples.size() << " orders=" << 2 * pairs << " trades=" << pairs
              << " p50_ms=" << samples[49] << " p95_ms=" << samples[94]
              << " p99_ms=" << samples[98] << '\n';
}
