#include "gamekit/movement/controller.hpp"
#include <limits>

namespace gamekit::movement {
MotionContribution consume_impulse(Impulse& st,Pose pose,double dt,const ActorSpatialRules& space) noexcept{
    if(!(dt>0)||!std::isfinite(dt)||st.push_remaining_s<=1e-9||st.push_remaining_m<=1e-9)return {};
    const double slice=std::min(dt,st.push_remaining_s);
    const double distance=st.push_remaining_m*slice/st.push_remaining_s;
    st.push_remaining_m=std::max(0.,st.push_remaining_m-distance);
    st.push_remaining_s=std::max(0.,st.push_remaining_s-slice);
    st.push_direction=space.project(pose,st.push_direction);
    return {MotionSource::forced,st.push_direction,distance,slice,std::numeric_limits<double>::infinity(),false};
}
Vec3 displacement(const MotionContribution& c,Pose pose,SpeedAdjustment adjust,void* user){
    if(!c.active()||!(c.limit_m>=0))return {};
    const auto speed=adjust?adjust(user,{pose.p,c.direction},c.distance_m/c.seconds):c.distance_m/c.seconds;
    return scale(c.direction,std::clamp(speed*c.seconds,-c.limit_m,c.limit_m));
}
}
