#include "gamekit/reservation/reservation.hpp"
#include <iostream>

int main() {
    using namespace gamekit::reservation;
    ReservationPool station(42, 1);
    if (!station.advance(10)) return 1;
    const auto first = station.acquire(7, 5);
    if (!first || station.acquire(8, 2)) return 1;
    if (!station.advance(15) || station.valid(*first)) return 1;
    const auto second = station.acquire(8, 2);
    if (!second || station.release(*first) || !station.release(*second)) return 1;
    std::cout << "station=" << second->resource << " available=" << station.available() << '\n';
    return station.available() == 1 ? 0 : 1;
}
