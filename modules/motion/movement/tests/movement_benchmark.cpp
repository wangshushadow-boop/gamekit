#include "gamekit/movement/curve.hpp"
#include "gamekit/movement/motion.hpp"
#include "gamekit/movement/trajectory.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
using namespace gamekit::movement;

uint64_t run(uint32_t count){
    Vec3 position{0,1,0},velocity{1,0,0};
    uint64_t launches=0;
    for(uint32_t i=0;i<count;++i){
        if(position.y<=0){
            velocity.y=2.+6.*curve_progress(Curve::smooth,.01*(1+i%50),.5);
            ++launches;
        }
        const auto step=integrate(velocity,{0,-9.81,0},.02);
        position=gamekit::math::add(position,step.delta);
        position.y=std::max(0.,position.y);
        velocity=step.velocity;
    }
    return launches+static_cast<uint64_t>(position.x);
}
int main(){
    constexpr uint32_t count=100000;
    const auto start=std::chrono::steady_clock::now();
    const auto checksum=run(count);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::cout<<"jump_and_displacement iterations="<<count<<" ms="<<std::chrono::duration<double,std::milli>(elapsed).count()
             <<" checksum="<<checksum<<'\n';
    if (!checksum) return 1;

    constexpr TrajectorySegment burn[]{{1, {}}, {3, {2, 0, 0}}};
    constexpr TrajectorySegment drift[]{{2, {}}, {1, {-2, 0, 0}}};
    constexpr uint32_t predictions = 10000;
    const auto begin = std::chrono::steady_clock::now();
    double total = 0;
    for (uint32_t i = 0; i < predictions; ++i) {
        const auto result = predict_encounter({{}, {}, burn}, {{4, .01 * (i % 100), 0}, {}, drift}, 1.5);
        if (!result || !result->first_contact_s) return 2;
        total += result->closest_distance_m + *result->first_contact_s;
    }
    const auto time = std::chrono::steady_clock::now() - begin;
    std::cout << "predict_encounter iterations=" << predictions << " ms="
              << std::chrono::duration<double, std::milli>(time).count() << " checksum=" << total << '\n';
    return total > 0 ? 0 : 3;
}
