#include "gamekit/spatial/spatial_index.hpp"
#include <iostream>

int main(){
    using namespace gamekit::spatial;
    SpatialIndex space{CartesianSpace{},2.};
    space.put(1,{0,0,0});
    space.put(2,{4,0,0});
    const auto closest=space.nearest({1,0,0},2);
    if(!closest)return 1;
    std::cout<<"nearest="<<closest->id<<'\n';
    return closest->id==1?0:1;
}
