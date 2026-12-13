#include "gamekit/vehicle/vehicle.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <vector>

int main() {
    using namespace gamekit::vehicle;
    using Clock = std::chrono::steady_clock;
    std::vector<Vehicle> cars(10000, Vehicle(4));
    std::array<double, 100> times{};
    for (auto& ms : times) {
        const auto start = Clock::now();
        RiderId driver = 1;
        for (auto& car : cars) {
            const auto passenger = driver + 1;
            if (!car.board(driver, 0, true) || !car.board(passenger, 3) ||
                !car.change_seat(passenger, 1) || !car.handover(driver, passenger, true) ||
                car.driver() != passenger || car.occupant(1) != driver ||
                !car.leave(driver) || !car.leave(passenger)) return 1;
            driver += 2;
        }
        ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    }
    std::sort(times.begin(), times.end());
    std::cout << "vehicles=" << cars.size() << " rounds=" << times.size()
              << " p50_ms=" << times[49] << " p95_ms=" << times[94]
              << " p99_ms=" << times[98] << '\n';
}
