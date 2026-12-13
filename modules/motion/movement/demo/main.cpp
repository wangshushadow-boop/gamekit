#include "gamekit/movement/motion.hpp"
#include <iostream>

int main(){
    using namespace gamekit::movement;
    // 宿主选择加速度方向。自由空间可直接使用位移，有碰撞时交给求解器。
    const auto step=integrate(Vec3{2,5,0},Vec3{0,-10,0},.5);
    std::cout<<"x="<<step.delta.x<<" height="<<step.delta.y<<'\n';
    return step.delta.x==1&&step.delta.y==1.25?0:1;
}
