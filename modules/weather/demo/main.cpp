#include "gamekit/weather/weather.hpp"
#include <iostream>

int main() {
    using namespace gamekit::weather;
    constexpr WeatherRule rules[] = {
        {10, 3, 30, 60, 1, .4, true},
        {20, 2, 10, 30, 5, .9, false}
    };
    const WeatherSchedule schedule({180, 10, 28, rules}, 43, 50);
    for (unsigned tick = 0; tick <= 9000; tick += 1500) {
        const auto frame = schedule.at(tick);
        std::cout << "tick=" << tick << " type=" << frame.type << " remaining_s=" << frame.remaining_s
                  << " day=" << frame.day_fraction << " temperature_c=" << frame.temperature_c << '\n';
        if (frame.remaining_s <= 0 || frame.temperature_c < 10 || frame.temperature_c > 28) return 1;
    }
}
