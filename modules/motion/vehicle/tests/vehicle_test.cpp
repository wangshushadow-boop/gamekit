#include "gamekit/vehicle/vehicle.hpp"
#include <iostream>
#include <limits>

using namespace gamekit::vehicle;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    Vehicle empty(0);
    CHECK(empty.driver() == 0 && !empty.board(1, 0, true) && !empty.handover(0, 1, true));
    CHECK(empty.restore({}) && !empty.restore({{1}}));

    Vehicle single(1);
    constexpr auto last = std::numeric_limits<RiderId>::max();
    CHECK(!single.board(0, 0, true) && !single.board(last, 0));
    CHECK(single.board(last, 0, true) && single.driver() == last);
    CHECK(!single.board(1, 0, true) && single.seat_of(last) == 0);
    CHECK(single.leave(last) && !single.leave(last) && single.driver() == 0);

    Vehicle car(3);
    CHECK(!car.seat_of(0) && !car.leave(0) && !car.change_seat(0, 1));
    CHECK(!car.board(1, 3) && car.occupant(3) == 0);
    CHECK(car.board(1, 1) && !car.board(2, 1) && car.occupant(1) == 1);
    CHECK(!car.board(1, 2) && !car.board(1, 0, true));
    CHECK(!car.change_seat(1, 0) && car.seat_of(1) == 1);
    CHECK(!car.handover(0, 1, true) && car.driver() == 0);
    CHECK(car.change_seat(1, 0, true) && car.driver() == 1 && !car.occupant(1));
    CHECK(car.board(2, 2));

    const auto saved = car.capture();
    CHECK(!car.change_seat(1, 2) && !car.change_seat(2, 0, true));
    CHECK(!car.change_seat(2, 3) && !car.change_seat(2, 2) && !car.change_seat(3, 1));
    CHECK(!car.handover(1, 2, false) && !car.handover(3, 2, true));
    CHECK(!car.handover(1, 1, true) && !car.handover(1, 3, true));
    CHECK(!car.handover(1, 0, true) && !car.leave(3));
    CHECK(car.capture() == saved);

    CHECK(car.handover(1, 2, true) && car.driver() == 2 && car.seat_of(1) == 2);
    CHECK(!car.handover(1, 2, true) && car.driver() == 2);
    CHECK(car.change_seat(2, 1) && car.driver() == 0 && car.seat_of(2) == 1);
    CHECK(car.leave(1) && !car.seat_of(1) && car.board(3, 2));

    Vehicle other(3);
    CHECK(other.restore(saved) && other.capture() == saved);
    CHECK(!other.restore({{1, 2}}) && !other.restore({{1, 2, 3, 4}}));
    CHECK(!other.restore({{2, 0, 2}}) && !other.restore({{0, 3, 3}}));
    CHECK(other.capture() == saved && other.driver() == 1 && car.driver() == 0);
    CHECK(other.restore({{0, 0, 0}}) && !other.driver() && !other.seat_of(2));
    CHECK(car.occupant(2) == 3 && car.occupant(1) == 2);

    Vehicle shuttle(1);
    CHECK(shuttle.board(10, 0, true));
    auto next = shuttle.config();
    next.seat_count = 4;
    CHECK(shuttle.validate_config(next) && shuttle.config().seat_count == 1);
    CHECK(shuttle.apply_config(next) && shuttle.driver() == 10 && shuttle.board(20, 3));
    const auto occupied = shuttle.capture();
    CHECK(!shuttle.validate_config({2}) && !shuttle.apply_config({2}));
    CHECK(!shuttle.apply_config({std::numeric_limits<std::size_t>::max()}));
    CHECK(shuttle.config().seat_count == 4 && shuttle.capture() == occupied);
    CHECK(shuttle.change_seat(20, 1) && shuttle.apply_config({2}));
    CHECK(shuttle.driver() == 10 && shuttle.seat_of(20) == 1 && !shuttle.board(30, 2));
    CHECK(!shuttle.restore(occupied) && shuttle.leave(20));
    CHECK(!shuttle.apply_config({0}) && shuttle.driver() == 10);
    CHECK(shuttle.leave(10) && shuttle.apply_config({0}) && !shuttle.board(10, 0, true));
}
