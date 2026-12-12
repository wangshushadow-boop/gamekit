#include "gamekit/movement/controller.hpp"
#include <stdexcept>
using namespace gamekit::movement;
int main(){
    static constexpr ActorSpatialRules::Operations ops{
        [](const void*,Vec3 a,Vec3 b)noexcept{return std::abs(a.x-b.x);},
        [](const void*,Vec3,Vec3)noexcept{return Vec3{1,0,0};},
        [](const void*,Pose,Vec3 d)noexcept{return d;},
        [](const void*,Pose&,double)noexcept{},
        [](const void*,Vec3,Vec3,Vec3 d)noexcept{return d;},
        [](const void*,Vec3 a,Vec3 b,Vec3)noexcept{return b.x-a.x;},
        [](const void*,Pose,SpatialFrame,Vec3,SpatialFrame)noexcept{return SpatialRelation{3,3,0,{1,0,0}};},
        [](const void*,const SpatialRelation& r,double stop)noexcept{return r.path_m-stop;},
        [](const void*,Pose&,Vec3,double)noexcept{},
        [](const void*,Pose,Vec3,Vec3 d,double)noexcept{return d;}
    };
    auto missing=ops;
    missing.project=nullptr;
    try{ActorSpatialRules invalid(nullptr,missing);return 10;}catch(const std::invalid_argument&){}
    ActorSpatialRules space(nullptr,ops);
    Impulse impulse{3,.3,{1,0,0}};
    if(consume_impulse(impulse,{},-1,space).active()||impulse.push_remaining_m!=3)return 1;
    const auto first=consume_impulse(impulse,{},.1,space);
    if(std::abs(displacement(first,{}).x-1)>1e-9)return 2;
    auto last=consume_impulse(impulse,{},.4,space);
    if(std::abs(last.distance_m-2)>1e-9||impulse.push_remaining_m>1e-9)return 3;
    last.limit_m=.75;
    if(displacement(last,{},[](void*,Pose,double v){return v*2;}).x!=.75)return 4;
    const double samples[]={0,.25,1};
    if(curve_progress(Curve::sampled,.75,1,samples)!=.625||
       curve_progress(Curve::smooth,.5,1,{})!=.5)return 5;
    const auto v=vertical_step(0,4,10,.2);
    if(std::abs(v.height-.6)>1e-9||v.speed!=2)return 6;
    if(translate({1,2,3},{2,0,0},.5).x!=2)return 7;
}
