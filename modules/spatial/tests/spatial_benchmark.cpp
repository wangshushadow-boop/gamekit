#include "gamekit/spatial/spatial_index.hpp"
#include <iostream>
#include <chrono>
using namespace gamekit::spatial;
uint64_t run(uint32_t count){
    SpatialIndex grid{CartesianSpace{},2.};
    uint64_t hits=0;
    for(uint32_t i=0;i<count;++i){
        const Vec3 point{double(i%128),0,double(i/128)};
        grid.put(1+i%4096,point);
        hits+=grid.within(point,2).size();
    }
    return hits;
}
int main(){
    constexpr uint32_t count=100000;
    const auto start=std::chrono::steady_clock::now();
    const auto checksum=run(count);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::cout<<"grid_update_and_query iterations="<<count<<" ms="<<std::chrono::duration<double,std::milli>(elapsed).count()
             <<" checksum="<<checksum<<'\n';
    return checksum?0:1;
}
