#pragma once
#include "../character_checks.hpp"
#include "nautilus/world_services.hpp"
#include <cstdlib>
#include <iostream>

// Release 构建也必须执行每个有副作用的操作。失败时保留步骤、源码位置和条件。
#define CHECK(expr) do { if(!(expr)){ std::cerr<<__FILE__<<':'<<__LINE__<<"  "<<#expr<<std::endl; std::exit(1); } } while(false)

namespace nautilus::test {
inline void step(const char* action){
    std::cout<<"[G1] "<<action<<std::endl;
}
}
