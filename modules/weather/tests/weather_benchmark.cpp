#include "gamekit/weather/weather.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace gamekit::weather;
    constexpr WeatherRule rules[] = {
        {0, 3, 30, 60, 1, .4, true},
        {1, 2, 10, 30, 5, .9, false}
    };
    const WeatherSchedule schedule({180, 10, 28, rules}, 43, 50);
    constexpr std::uint64_t count = 1'000'000;
    std::uint64_t rainy = 0;
    double total_temperature = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (std::uint64_t i = 0; i < count; ++i) {
        const auto frame = schedule.at(i * 137);
        rainy += frame.type == 1;
        total_temperature += frame.temperature_c;
    }
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    std::cout << "queries=" << count << " rainy=" << rainy << " mean_c=" << total_temperature / count
              << " ms=" << std::chrono::duration<double, std::milli>(elapsed).count() << '\n';
    return rainy > 0 && rainy < count && total_temperature >= 10 * count && total_temperature <= 28 * count ? 0 : 1;
}
