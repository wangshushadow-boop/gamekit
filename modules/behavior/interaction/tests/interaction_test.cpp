#include "gamekit/interaction/interaction.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

using namespace gamekit::interaction;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    const Query reach{2};
    const Query strict{.reach = 2, .include_boundary = false};
    CHECK(reach.check({1, 3, 1}) == Error::none);
    CHECK(strict.check({1, 3, 1}) == Error::out_of_reach);
    CHECK(strict.check({1, std::nextafter(2., 0.)}) == Error::none);
    CHECK(reach.check({1, std::nextafter(2., 3.)}) == Error::out_of_reach);
    CHECK(Query{0}.check({1, 0}) == Error::none);
    CHECK(Query{0}.check({1, .5, 1}) == Error::none);
    const Query cone{.reach = 2, .min_facing_cos = .5};
    CHECK(cone.check({1, 1, 0, .5}) == Error::none);
    CHECK(cone.check({1, 1, 0, std::nextafter(.5, 0.)}) == Error::outside_cone);
    CHECK(reach.check({1, 1, 0, -1}) == Error::none);

    const std::array rows{
        Candidate{.id = 4, .distance = 1, .priority = 9, .available = false},
        Candidate{2, 0}, Candidate{8, 2, 0, 1, 1}, Candidate{6, 2, 1, .5, 1},
        Candidate{9, 1, 0, .8, 1}, Candidate{3, 1, 0, .8, 1},
        Candidate{5, 3, 0, 1, 3}, Candidate{7, 0, 0, -1, 3}};
    CHECK(cone.select(rows).id == 9);
    CHECK(reach.select(rows).id == 7);
    CHECK(cone.select(rows).id == 9);
    auto locked = cone;
    locked.target = 2;
    CHECK(locked.select(rows).id == 2);
    locked.target = 4;
    CHECK(!locked.select(rows) && locked.select(rows).error == Error::unavailable);
    locked.target = 5;
    CHECK(locked.select(rows).error == Error::out_of_reach);
    locked.target = 7;
    CHECK(locked.select(rows).error == Error::outside_cone);
    locked.target = 99;
    CHECK(locked.select(rows).error == Error::not_found && !locked.select(rows).id);
    CHECK(locked.check(rows.front()) == Error::not_found);
    const std::array<Candidate, 0> empty{};
    CHECK(reach.select(empty).error == Error::not_found);
    const std::array rejected{rows.front(), rows.back()};
    CHECK(cone.select(rejected).error == Error::unavailable);
    const std::array<TargetId, 2> ids{42, 15};
    CHECK(reach.select(ids, [](TargetId id) { return Candidate{id, 1}; }).id == 42);

    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    constexpr auto inf = std::numeric_limits<double>::infinity();
    for (double value : {-1., nan, inf}) {
        CHECK(Query{value}.select(empty).error == Error::invalid_input);
        CHECK(reach.check({1, value}) == Error::invalid_input);
        CHECK(reach.check({1, 0, value}) == Error::invalid_input);
    }
    for (double value : {-1.1, 1.1, nan, inf}) {
        const Query invalid{.reach = 1, .min_facing_cos = value};
        CHECK(invalid.check({1, 1}) == Error::invalid_input);
        CHECK(invalid.select(rows).error == Error::invalid_input);
        CHECK(reach.check({1, 1, 0, value}) == Error::invalid_input);
    }
    CHECK(reach.check({0, 0}) == Error::invalid_input);
    const std::array mixed{Candidate{1, nan}, Candidate{2, 0}};
    CHECK(reach.select(mixed).id == 2);
    locked.target = 1;
    CHECK(locked.select(mixed).error == Error::invalid_input);
}
