#include "gamekit/movement/controller.hpp"
#include <iostream>
using namespace gamekit::movement;
int main(){
    const auto next=vertical_step(0,5,10,.5);
    const auto position=translate({0,next.height,0},{2,0,0},.5);
    std::cout<<"x="<<position.x<<" height="<<position.y<<'\n';
    return position.x==1&&position.y==1.25?0:1;
}
