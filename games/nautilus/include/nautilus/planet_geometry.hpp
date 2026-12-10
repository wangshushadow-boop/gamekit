#pragma once
#include "nautilus_api.h"
#include <array>
#include <algorithm>
#include <span>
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

// 业务地表采样与碰撞网格共用同一份地形数据及住宅几何。
struct TerrainGridPoint{unsigned x,y;double u,v;};
inline TerrainGridPoint terrain_grid(nautilus_vec3 p) noexcept {
    constexpr unsigned w=NAUTILUS_TERRAIN_WIDTH,h=NAUTILUS_TERRAIN_HEIGHT;
    constexpr double pi=std::numbers::pi;
    double longitude=std::atan2(p.z,p.x);if(longitude<0)longitude+=2*pi;
    const double x=longitude/(2*pi)*(w-1),y=std::acos(std::clamp(p.y,-1.,1.))/pi*(h-1);
    const auto ix=std::min(static_cast<unsigned>(x),w-2),iy=std::min(static_cast<unsigned>(y),h-2);
    return {ix,iy,x-ix,y-iy};
}
inline double terrain_height(std::span<const nautilus_terrain_sample> samples,double radius,nautilus_vec3 p) noexcept {
    constexpr unsigned w=NAUTILUS_TERRAIN_WIDTH;
    const double c=std::cos(home_distance_m/radius),s=std::sin(home_distance_m/radius);
    const double up=p.y*c-p.z*s;
    if(up>0){
        const double x=std::abs(p.x*radius/up),z=(p.z*c+p.y*s)*radius/up;
        for(const auto& b:home_floor)
            if(x<=b.size.x*.5&&std::abs(z-b.center.z)<=b.size.z*.5)
                return (radius+b.center.y+b.size.y*.5)/up-radius;
    }
    const auto t=terrain_grid(p);const auto k=t.y*w+t.x;
    const auto a=std::lerp(double(samples[k].height_m),double(samples[k+1].height_m),t.u);
    const auto b=std::lerp(double(samples[k+w].height_m),double(samples[k+w+1].height_m),t.u);
    return std::lerp(a,b,t.v);
}
inline uint32_t terrain_surface(std::span<const nautilus_terrain_sample> samples,nautilus_vec3 p) noexcept {
    const auto t=terrain_grid(p);
    return samples[(t.y+(t.v>=.5))*NAUTILUS_TERRAIN_WIDTH+t.x+(t.u>=.5)].surface;
}
inline double resource_height(uint32_t kind,double radius) noexcept{return kind==NAUTILUS_WOOD?3.:2*radius;}
inline double building_height(double radius) noexcept{return 2*radius;}
}
