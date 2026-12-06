#pragma once
#include "nautilus_api.h"
#include <array>
#include <cmath>
#include <numbers>

namespace nautilus {
// 每个经纬格沿同一对角线分割。极点只保留一面，经度接缝复用同一法向。
inline nautilus_vec3 terrain_direction(unsigned x,unsigned y){
    constexpr auto w=NAUTILUS_TERRAIN_WIDTH,h=NAUTILUS_TERRAIN_HEIGHT;
    if(y==0)return {0,1,0};
    if(y==h-1)return {0,-1,0};
    const double theta=std::numbers::pi*y/(h-1),phi=2*std::numbers::pi*(x%(w-1))/(w-1);
    return {std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
}
template<class Emit> void terrain_triangles(Emit emit){
    constexpr unsigned w=NAUTILUS_TERRAIN_WIDTH,h=NAUTILUS_TERRAIN_HEIGHT;
    for(unsigned y=0;y<h-1;++y)for(unsigned x=0;x<w-1;++x){
        const unsigned k=y*w+x;
        if(y>0)emit(k,k+1,k+w);
        if(y+2<h)emit(k+1,k+w+1,k+w);
    }
}
struct FloorBlock{nautilus_vec3 center,size;};
inline constexpr double home_distance_m=6.;
inline constexpr auto home_floor=[]{
    std::array<FloorBlock,6> blocks{};
    blocks[0]={{0,.1,0},{6,.8,5}};
    for(unsigned i=0;i<5;++i){
        const double top=.5-.1*i;
        blocks[i+1]={{0,(top-.35)*.5,2.7+.4*i},{1.68,top+.35,.4}};
    }
    return blocks;
}();
inline double scenery_height(const nautilus_scenery& s){
    if(s.kind==NAUTILUS_SCENERY_HOME_WALL)return 3.2;
    if(s.kind==NAUTILUS_SCENERY_YARD_FENCE)return .95;
    if(s.kind>=NAUTILUS_SCENERY_TREE&&s.kind<=NAUTILUS_SCENERY_DRY_TREE)return 3.;
    return 2*s.radius_m;
}
}
