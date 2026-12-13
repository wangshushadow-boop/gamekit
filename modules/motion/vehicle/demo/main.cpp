#include "gamekit/vehicle/vehicle.hpp"
#include <iostream>

int main() {
    using namespace gamekit::vehicle;
    Vehicle car(2);
    if (!car.board(10, Vehicle::driver_seat, true) || !car.board(20, 1)) return 1;
    if (car.change_seat(20, Vehicle::driver_seat, true) || car.occupant(1) != 20) return 1;
    std::cout << "driver=" << car.driver() << " passenger=" << car.occupant(1) << '\n';
    if (!car.handover(10, 20, true) || car.driver() != 20 || car.occupant(1) != 10) return 1;
    std::cout << "new driver=" << car.driver() << " passenger=" << car.occupant(1) << '\n';
    return car.leave(10) && car.leave(20) && !car.driver() ? 0 : 1;
}
