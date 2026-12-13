#include "gamekit/spatial/spatial_index.hpp"
#include "gamekit/spatial/target_query.hpp"
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace gamekit::spatial;
namespace {
enum class Group {store,route};
struct Layers {
    using Layer=Group;
    static constexpr std::size_t count=2;
    static constexpr LayerMask default_mask=layer(Group::store);
    static bool accepts(EntityId id,Group){return id<100;}
};
}

int main(){
    const std::array<TargetCandidate, 5> candidates{{{1,0,0}, {2,0,2}, {3,2,0}, {4,0,-2}, {5,0,3}}};
    TargetQuery query{SPATIAL_TARGET_CIRCLE, 0, 0, 0, 0, 2, 0};
    std::array<std::uint32_t, 5> mask{};
    if (query_targets(query, candidates, mask) != SPATIAL_OK ||
        mask != std::array<std::uint32_t, 5>{1,1,1,1,0}) return 1;
    query.shape = SPATIAL_TARGET_SECTOR;
    query.forward_z = 5;
    query.half_angle_deg = 90;
    if (query_targets(query, candidates, mask) != SPATIAL_OK ||
        mask != std::array<std::uint32_t, 5>{1,1,1,0,0}) return 1;
    query.half_angle_deg = 0;
    if (query_targets(query, candidates, mask) != SPATIAL_OK ||
        mask != std::array<std::uint32_t, 5>{1,1,0,0,0}) return 1;
    query.forward_z = 0;
    if (query_targets(query, candidates, mask) != SPATIAL_INVALID_ARGUMENT ||
        mask != std::array<std::uint32_t, 5>{1,1,0,0,0}) return 1;

    // 后面的非法候选和过短缓冲区都不得部分改写掩码。
    query.forward_z=1;
    auto invalid=candidates;
    invalid.back().id=0;
    const auto before=mask;
    if(query_targets(query,invalid,mask)!=SPATIAL_INVALID_ARGUMENT||mask!=before)return 18;
    if(query_targets(query,candidates,std::span{mask}.first(4))!=SPATIAL_INVALID_ARGUMENT||mask!=before)return 19;

    SpatialIndex grid{CartesianSpace{},4.};
    grid.put(9,{1,0,0});
    grid.put(3,{-1,0,0});
    grid.put(2,{3,3,3});
    // 同一格内的点仅在粗筛时保留，最近点同距时取较小编号。
    for(bool indexed:{true,false,true}){
        if(!grid.apply_config({4,indexed})||grid.config().indexed!=indexed)return 22;
        if(grid.occupied_cells()!=(indexed?2u:0u))return 23;
        if(grid.range_candidates({},1).size()!=3||grid.within({},1).size()!=2)return 1;
        if(grid.box_candidates({},{1,0,0}).size()!=2||grid.bounds({},{1,0,0}).size()!=1)return 2;
        const auto hit=grid.nearest({},1);
        if(!hit||hit->id!=3||grid.nearest({},.5))return 3;
    }
    grid.put(2,{.25,0,0});
    const auto moved=grid.nearest({},1);
    if(!moved||moved->id!=2||grid.size()!=3)return 4;
    // 极小的正格宽会让已有坐标越界，关闭索引也必须拒绝。
    for(double width:{0.,-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),1e-18}){
        const Config invalid_grid{width,false};
        if(grid.validate_config(invalid_grid)||grid.apply_config(invalid_grid))return 5;
        if(grid.config().width_m!=4||!grid.config().indexed||grid.occupied_cells()!=2||grid.within({},1).size()!=3)return 6;
    }

    SpatialIndex<Layers,int> map{CartesianSpace{},1.};
    map.put(7,{-1,0,0},Group::store,3);
    map.put(9,{},Group::route);
    if(map.within({},1).size()!=1||map.payload(7,Group::store)!=3)return 7;
    map.put(7,{8,0,0},Group::store,4);
    auto next=map.config();
    next.width_m=3;
    next.indexed=false;
    if(!map.validate_config(next)||map.config().width_m!=1||map.occupied_cells()!=2)return 24;
    if(!map.apply_config(next)||map.config().width_m!=3||map.occupied_cells()!=0)return 25;
    const auto store=map.find(7);
    if(!store||store->cell!=Cell{2,0,0}||map.size(Group::store)!=1)return 26;
    if(!map.within({},1).empty()||map.payload(7,Group::store)!=4)return 8;
    if(map.ids_within({},1,layer(Group::route))!=std::vector<EntityId>{9})return 9;
    try{map.put(100,{},Group::store);return 10;}catch(const std::invalid_argument&){}
    try{map.put(7,{},Group::route,9);return 20;}catch(const std::logic_error&){}
    if(map.payload(7,Group::store)!=4||!map.within({},1).empty())return 21;
    if(!map.erase(9)||map.erase(9))return 11;

    SpatialIndex sphere{SphericalSpace{10},2.};
    sphere.put(1,{0,1,0});
    // 两点弦长小于 15 米，弧长大于 15 米。
    if(!sphere.within({1,0,0},15).empty()||sphere.within({1,0,0},16).size()!=1)return 12;
    if(sphere.nearest({1,0,0},15)||!sphere.nearest({1,0,0},16))return 13;
    if(sphere.bounds({-1,9,-1},{1,10,1}).size()!=1)return 14;
    if(std::abs(sphere.distance({1,0,0},{0,1,0})-5*std::numbers::pi)>1e-10)return 15;
    try{sphere.put(1,{});return 16;}catch(const std::invalid_argument&){}
    if(sphere.within({0,1,0},0).size()!=1)return 17;
}
