#include "gamekit/physics/gravity.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace gamekit::physics;

#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << " " << #x << '\n'; return 1; } } while (false)

bool near(Vector a, Vector b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) < 1e-9;
}

bool rejects(const auto& operation) {
    try { operation(); }
    catch (const std::invalid_argument&) { return true; }
    return false;
}

int main() {
    CHECK(near(sample_gravity({}, {}), {}));
    GravityField fields[] = {
        {UniformGravity{{0, -8, 0}}},
        {.effect = RadialGravity{10}, .center = {3, 0, 4}}
    };
    CHECK(near(sample_gravity({}, fields), {6, -8, 8}));
    CHECK(near(sample_gravity({3, 0, 4}, fields), {0, -8, 0}));

    // 两个相向引力源在中点抵消。参考半径内强度有界，外侧按距离平方反比衰减。
    GravityField sources[] = {
        {.effect = RadialGravity{8, 2}, .center = {-4, 0, 0}},
        {.effect = RadialGravity{8, 2}, .center = {4, 0, 0}, .velocity = {-2, 0, 0}}
    };
    CHECK(near(sample_gravity({}, sources), {}));
    CHECK(near(sample_gravity({}, sources, 1), {6, 0, 0}));
    CHECK(near(sample_gravity({}, sources, 1.5), {6, 0, 0}));
    CHECK(near(sample_gravity({}, sources, 2), {-2, 0, 0}));
    CHECK(near(sample_gravity({}, sources, 3), {-10, 0, 0}));
    CHECK(near(sample_gravity({}, sources, 1), {6, 0, 0}));

    // 四分之一过渡处权重为 5/32，区分平滑过渡和线性插值。
    GravityField zones[] = {
        {.effect = ZeroGravity{}, .velocity = {1, 0, 0}, .radius_m = 6, .transition_m = 4},
        {.effect = UniformGravity{{0, -8, 0}}},
        {.effect = UniformGravity{{8, 0, 0}}, .radius_m = 6, .transition_m = 4}
    };
    CHECK(near(sample_gravity({2, 0, 0}, zones), {}));
    CHECK(near(sample_gravity({4, 0, 0}, zones), {2, -4, 0}));
    CHECK(near(sample_gravity({6, 0, 0}, zones), {0, -8, 0}));
    CHECK(near(sample_gravity({-5, 0, 0}, zones, 1), {1.25, -8, 0}));
    std::swap(zones[0], zones[2]);
    CHECK(near(sample_gravity({4, 0, 0}, zones), {2, -4, 0}));
    zones[2].transition_m = 0;
    CHECK(near(sample_gravity({6, 0, 0}, zones), {}));
    CHECK(near(sample_gravity({6.1, 0, 0}, zones), {0, -8, 0}));
    zones[0].effect = ZeroGravity{};
    zones[2].transition_m = 4;
    CHECK(near(sample_gravity({4, 0, 0}, zones), {0, -4, 0}));

    CHECK(rejects([] { (void)sample_gravity({NAN, 0, 0}, {}); }));
    CHECK(rejects([] { (void)sample_gravity({}, {}, -1); }));
    CHECK(rejects([] { (void)sample_gravity({}, {}, INFINITY); }));
    const GravityField invalid[] = {
        {.effect = RadialGravity{-1}}, {.effect = RadialGravity{8, -1}},
        {.effect = UniformGravity{{0, NAN, 0}}},
        {.center = {0, 0, INFINITY}}, {.velocity = {NAN, 0, 0}},
        {.radius_m = -1}, {.transition_m = -1}, {.radius_m = 1, .transition_m = 2}
    };
    for (auto field : invalid) {
        CHECK(!validate_gravity_field(field));
        CHECK(rejects([&] { (void)sample_gravity({}, std::span{&field, 1}); }));
    }
    const double large = std::numeric_limits<double>::max();
    GravityField fast[] = {{.effect = RadialGravity{8}, .velocity = {large, 0, 0}}};
    CHECK(rejects([&] { (void)sample_gravity({}, fast, 2); }));
    GravityField strong[] = {{UniformGravity{{large, 0, 0}}}, {UniformGravity{{large, 0, 0}}}};
    CHECK(rejects([&] { (void)sample_gravity({}, strong); }));
}
