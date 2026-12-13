#include "gamekit/weather/weather.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::weather;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

bool rejected(Climate climate, std::uint32_t hz = 50) {
    try {
        WeatherSchedule schedule(climate, 43, hz);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

int main() {
    WeatherRule rules[] = {
        {0, 50, 60, 180, 1, .45, true}, {1, 30, 30, 90, 3, .85, false},
        {4, 15, 20, 60, 1, .95, false}, {5, 5, 15, 45, 12, .95, false}
    };
    const Climate climate{180, 10, 28, rules};
    WeatherSchedule schedule(climate, 43, 50);
    const auto first = schedule.at(0);
    CHECK(first.type == 0 && first.remaining_s == 133 && first.wind_mps == 1 && first.humidity == .45);
    CHECK(first.day_fraction == .2216 && std::abs(first.temperature_c - 17.402527147022727) < 1e-10);
    CHECK(std::abs(first.seasonal_moisture - .5) < 1e-12);
    const auto before = schedule.at(133 * 50 - 1);
    CHECK(before.type == 0 && std::abs(before.remaining_s - .02) < 1e-12);
    const auto rain = schedule.at(133 * 50);
    CHECK(rain.type == 1 && rain.remaining_s == 52 && rain.wind_mps == 3 && rain.humidity == .85);
    CHECK(schedule.at(185 * 50).remaining_s == 31);
    CHECK(schedule.at(792 * 50).type == 4 && schedule.at(1486 * 50).type == 5);
    const auto next = schedule.at(2717 * 50);
    CHECK(next.type == first.type && next.remaining_s == first.remaining_s && next.day_fraction != first.day_fraction);
    CHECK(std::abs(schedule.at(180 * 50).temperature_c - first.temperature_c) < 1e-10);

    const WeatherSchedule rebuilt(climate, 43, 50), other(climate, 44, 50), slower(climate, 43, 1);
    CHECK(other.at(0) != first && slower.at(133) == rain);
    rules[0].wind_mps = 20;
    CHECK(schedule.at(0) == first);
    const auto late = std::numeric_limits<std::uint64_t>::max();
    CHECK(schedule.at(late) == rebuilt.at(late));
    CHECK(schedule.at(late).remaining_s == schedule.at(late % (2717 * 50)).remaining_s);
    CHECK(schedule.at(0) == first);

    auto changed = schedule.config();
    changed.day_length_s = 90;
    changed.weather[1].wind_mps = 9;
    CHECK(schedule.validate_config(changed));
    CHECK(schedule.config().weather[1].wind_mps == 3 && schedule.at(133 * 50) == rain);
    CHECK(schedule.apply_config(changed));
    const auto updated = schedule.at(133 * 50);
    CHECK(updated.wind_mps == 9 && updated.day_fraction != rain.day_fraction);
    CHECK(updated == WeatherSchedule(changed, 43, 50).at(133 * 50));
    changed.weather[1].humidity = 2;
    CHECK(!schedule.validate_config(changed) && !schedule.apply_config(changed));
    CHECK(schedule.config().weather[1].humidity == .85 && schedule.at(133 * 50) == updated);
    CHECK(schedule.apply_config(climate) && schedule.at(late) == rebuilt.at(late));

    WeatherRule fixed_rule[] = {{42, 1, 1, 1, 0, 0, true}};
    Climate simple{1, -5, -5, fixed_rule};
    auto& fixed = simple.weather;
    const WeatherSchedule single(simple, 0, 49);
    CHECK(single.at(49).type == 42 && single.at(49).remaining_s == 1 && single.at(49).temperature_c == -5);
    CHECK(rejected(simple, 0) && rejected({1, 0, 1, {}}));
    CHECK(rejected({0, 0, 1, rules}) && rejected({1, 1, 0, rules}));
    CHECK(rejected({1, 0, std::numeric_limits<double>::infinity(), rules}));
    fixed[0].weight = 0;
    CHECK(rejected(simple));
    fixed[0] = {42, 1, 0, 1, 0, 0, false};
    CHECK(rejected(simple));
    fixed[0] = {42, 1, 2, 1, 0, 0, false};
    CHECK(rejected(simple));
    fixed[0] = {42, 1, 1, 1, -1, 0, false};
    CHECK(rejected(simple));
    fixed[0] = {42, 1, 1, 1, 0, 1.1, false};
    CHECK(rejected(simple));
    fixed[0].humidity = std::numeric_limits<double>::quiet_NaN();
    CHECK(rejected(simple));
    constexpr auto max = std::numeric_limits<std::uint32_t>::max();
    fixed[0] = {42, 1, max, max, 0, 1, true};
    CHECK(rejected(simple, max));
    WeatherSchedule fast(climate, 43, max);
    const auto prior = fast.at(late);
    CHECK(!fast.validate_config(simple) && !fast.apply_config(simple));
    CHECK(fast.at(late) == prior && fast.config().weather.size() == 4);
}
