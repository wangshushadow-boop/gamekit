#include <chrono>
#include <cstdint>
#include <iostream>
#include <string_view>

std::string_view workload();
uint64_t run(uint32_t iterations);
int main(){
    constexpr uint32_t iterations=100000;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    const auto checksum=run(iterations);
    const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    std::cout<<workload()<<" iterations="<<iterations<<" elapsed_ms="<<ms<<" checksum="<<checksum<<'\n';
    return checksum?0:1;
}
