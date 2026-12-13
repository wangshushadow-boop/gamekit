#include "gamekit/movement/motion.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/ecs/systems/spatial_system.hpp"
#include "gamekit/spatial/navigation.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
namespace nautilus {
double SpatialSystem::building_radius(uint32_t kind) const noexcept{
    const auto* building = config_.industry.construction.building(kind);
    return building ? building->radius_m : 0.;
}
double SpatialSystem::resource_radius(uint32_t kind) const noexcept{
    return kind==NAUTILUS_WOOD?config_.tree_radius_m:config_.rock_radius_m;
}

namespace {
using gamekit::spatial::NavigationRequest;
using gamekit::spatial::NavigationResult;
using gamekit::spatial::Point;
using gamekit::spatial::SpatialQuery;
Point point(Vec3 p){return {p.x,p.y,p.z};}
Vec3 vector(Point p){return {p[0],p[1],p[2]};}

// 无引擎测试的球面参考提供者；框架没有几何算法实现。
int32_t reference_query(void*,const double* line,const double* spheres,uint32_t count,
    double radius,double margin,int32_t escape){
    return surface_segment_blocked({line[0],line[1],line[2]},{line[3],line[4],line[5]},
        {spheres,size_t(count)*4},radius,margin,escape)?1:0;
}
bool blocked(SpatialQuery query,std::span<const double> obstacles,double radius,
    Vec3 from,Vec3 to,double clearance,bool escape){
    const auto a=scale(from,radius),b=scale(to,radius);
    if(!query.provider)query={reference_query,nullptr};
    return query.blocked({a.x,a.y,a.z,b.x,b.y,b.z},obstacles,radius,clearance,escape);
}

// Nautilus 球面局部运动策略：只选择方向和推进姿态，几何检测由提供者完成。
// 玩家和冲撞不自动绕障；不维护第二套物理状态。
class SurfaceNavigation final: public gamekit::spatial::Navigation {
public:
    SurfaceNavigation(SpatialQuery q,std::span<const double> shapes,double r,bool slide):query_(q),shapes_(shapes),radius_(r),slide_(slide){}
    NavigationResult move(const NavigationRequest& request) const noexcept override {
        Pose pose{scale(vector(request.position),1/radius_),vector(request.forward)};
        double remaining=request.distance_m,travelled=0;
        const double max_step=std::min(.08,request.clearance_m*.5);
        while(std::abs(remaining)>1e-9){
            const double step=std::clamp(remaining,-max_step,max_step);
            double moved=step;
            Pose next=pose;advance(next,step/radius_);
            const bool direct=clear(pose,next,request.clearance_m);
            if(request.avoid&&step>0){
                const double look=std::max(step,request.clearance_m*2);
                Pose probe=pose;advance(probe,look/radius_);
                if(!direct||!clear(pose,probe,request.clearance_m)){
                    bool found=false;
                    // 小范围固定角度试探，不进行全局路径规划。
                    for(double angle:{.5235987756,-.5235987756,1.0471975512,-1.0471975512,1.5707963268,-1.5707963268,2.0943951024,-2.0943951024}){
                        Pose candidate=pose;turn(candidate,angle);
                        probe=candidate;advance(probe,look/radius_);
                        if(!clear(pose,probe,request.clearance_m))continue;
                        advance(candidate,step/radius_);
                        if(!clear(pose,candidate,request.clearance_m))continue;
                        next=candidate;found=true;break;
                    }
                    if(!found&&!direct)break;
                }
            }else if(!direct){
                if(!slide_||!slide_along_obstacle(pose,next,step,request.clearance_m,moved))break;
            }
            pose=next;remaining-=step;travelled+=moved;
        }
        return {point(scale(pose.p,radius_)),point(pose.f),travelled,std::abs(remaining)>1e-9};
    }
private:
    bool slide_along_obstacle(Pose pose,Pose& next,double step,double clearance,double& moved) const noexcept {
        for(size_t i=0;i<shapes_.size();i+=4){
            const Vec3 center{shapes_[i]/radius_,shapes_[i+1]/radius_,shapes_[i+2]/radius_};
            const Vec3 offset{center.x-pose.p.x,center.y-pose.p.y,center.z-pose.p.z};
            const double reach=(shapes_[i+3]+clearance+std::abs(step))/radius_;
            if(dot(offset,offset)>reach*reach)continue;
            if(!blocked(query_,shapes_.subspan(i,4),radius_,pose.p,next.p,clearance,true))continue;
            // 只保留输入沿障碍边缘的分量；正面顶住时不替玩家选边。
            const Vec3 inward=toward(pose.p,center);
            Pose tangent{pose.p,inward};
            turn(tangent,std::numbers::pi/2);
            const double side=dot(pose.f,tangent.f);
            if(std::abs(side)<1e-6)return false;
            const double heading=std::atan2(-dot(pose.f,inward),side);
            advance(tangent,step*side/radius_);
            if(!clear(pose,tangent,clearance))return false;
            turn(tangent,heading);
            next=tangent;moved=std::copysign(std::abs(step*side),step);
            return true;
        }
        return false;
    }
    bool clear(Pose from,Pose to,double clearance) const noexcept {
        return !blocked(query_,shapes_,radius_,from.p,to.p,clearance,true);
    }
    SpatialQuery query_;
    std::span<const double> shapes_;
    double radius_;
    bool slide_;
};
}
void SpatialSystem::refresh_obstacles(std::span<const nautilus_scenery> scenery,std::span<const nautilus_resource> resources,std::span<const nautilus_building> buildings){
    if(scheduler_.config().dirty_obstacles&&!obstacles_dirty_)return;
    profiler_.rebuild();
    obstacles_.clear();max_obstacle_radius_=0;
    cells_.clear(Layer::scenery);
    scenery_count_=scenery.size();resource_count_=resources.size();
    obstacles_.reserve(4*(scenery.size()+resources.size()+buildings.size()));
    const auto add=[&](Vec3 p,double r){
        p=surface_meters(p,config_.radius);
        max_obstacle_radius_=std::max(max_obstacle_radius_,r);
        obstacles_.insert(obstacles_.end(),{p.x,p.y,p.z,r});
    };
    yard_fences_.clear();
    for(const auto& s:scenery){
        const auto slot=yard_fences_.size();
        cells_.put(SceneLayers::geometry|slot,s.p,Layer::scenery,slot);
        yard_fences_.push_back(s.kind==NAUTILUS_SCENERY_YARD_FENCE);
        add(s.p,s.radius_m);
    }
    // 资源冷却不改变足迹；建造和拆除在动作处理后同一固定步生效。
    for(const auto& r:resources)add(r.p,resource_radius(r.kind));
    for(const auto& b:buildings)add(b.p,building_radius(b.kind));
    // 同一步新建或恢复的建筑已经入格，碰撞缓存刷新前查询也要覆盖其半径。
    for(const auto& def:config_.industry.construction.buildings)max_obstacle_radius_=std::max(max_obstacle_radius_,def.radius_m);
    obstacles_dirty_=false;
}
bool SpatialSystem::clear_footprint(Vec3 p,double radius)const noexcept{
    std::vector<double> scratch;
    auto shapes=local_obstacles(p,p,radius,scratch);
    return !blocked(spatial_query_,shapes,config_.radius,p,p,radius,false);
}
// AI 可额外感知动态遮挡，不能借助回调绕过共享几何的视线限制。
bool SpatialSystem::perception_visible(Vec3 from,Vec3 to) const noexcept {
    if(!visible(from,to))return false;
    if(!spatial_query_.provider)return true;
    std::vector<double> scratch;
    return !blocked(spatial_query_,local_obstacles(from,to,0,scratch),config_.radius,from,to,0,false);
}
bool SpatialSystem::visible(Vec3 from,Vec3 to) const noexcept {
    std::vector<double> scratch;
    const auto shapes=local_obstacles(from,to,0,scratch);
    // 动作可见性固定使用共享几何；外部参考移动提供者不能改变双端攻击准入。
    return !surface_segment_blocked(scale(from,config_.radius),scale(to,config_.radius),shapes,config_.radius,0,false);
}
bool SpatialSystem::can_approach(Vec3 from,Vec3 goal) const noexcept {
    // 只表示目标近旁或存在局部可行步，不冒充全局可达性。
    if(distance(from,goal)<=1)return true;
    Pose probe{from,toward(from,goal)};
    // AI 探测只读，不调用实际运动执行器。
    std::vector<double> scratch;
    const auto shapes=local_obstacles(from,from,.08+3*config_.player_radius_m,scratch);
    const SurfaceNavigation nav(spatial_query_,shapes,config_.radius,false);
    return !nav.move({point(scale(probe.p,config_.radius)),point(probe.f),.08,config_.player_radius_m,true}).blocked;
}
bool SpatialSystem::move_pose(Pose& pose,double distance_m,double clearance,bool avoid,bool slide,double height,std::span<const double> bodies) const noexcept {
    // 所有局部步、绕障探针和侧滑均在最大行程+探测余量内；保留原始障碍顺序。
    std::vector<double> scratch;
    auto shapes=local_obstacles(pose.p,pose.p,std::abs(distance_m)+3*clearance+.08,scratch,height);
    if(!bodies.empty()){
        if(shapes.data()!=scratch.data())scratch.assign(shapes.begin(),shapes.end());
        scratch.insert(scratch.end(),bodies.begin(),bodies.end());
        shapes=scratch;
    }
    if(surface_motion_){
        const gamekit_surface_motion_request request{{pose.p.x,pose.p.y,pose.p.z},
            {pose.f.x,pose.f.y,pose.f.z},distance_m,config_.radius,clearance,int32_t(avoid),int32_t(slide)};
        gamekit_surface_motion_result result{};
        if(surface_motion_(motion_user_,&request,shapes.data(),uint32_t(shapes.size()/4),&result)!=0)return false;
        const Pose actual{{result.p[0],result.p[1],result.p[2]},{result.f[0],result.f[1],result.f[2]}};
        // 无效反馈不允许污染世界状态，也不在同一步回退到另一个运动权威。
        if(!valid_pose(actual)||(result.blocked!=0&&result.blocked!=1)||
            distance(pose.p,actual.p)>std::abs(distance_m)+.01)return false;
        pose=actual;
        return result.blocked==0;
    }
    const SurfaceNavigation nav(spatial_query_,shapes,config_.radius,slide);
    const auto result=nav.move({point(scale(pose.p,config_.radius)),point(pose.f),distance_m,clearance,avoid});
    if(std::abs(result.travelled_m)>1e-9)
        pose={scale(vector(result.position),1/config_.radius),vector(result.forward)};
    return !result.blocked;
}
void SpatialSystem::move_vertical(ActorRuntime& actor,double dt)const{
    const double previous_height=surface_height(actor);
    const double gravity=config_.gravity;
    if(vertical_motion_){
        double actual[2]{};
        if(vertical_motion_(motion_user_,surface_height(actor),surface_vertical_speed(actor),gravity,dt,actual)!=0||
           !std::isfinite(actual[0])||!std::isfinite(actual[1])||actual[0]<0||
           (actual[0]==0&&actual[1]!=0))throw std::runtime_error("invalid motion feedback");
        surface_height(actor)=actual[0];surface_vertical_speed(actor)=actual[1];
    }else{
        const auto next=gamekit::movement::integrate(surface_vertical_speed(actor),-gravity,dt);
        surface_height(actor)=std::max(0.,previous_height+next.delta);
        surface_vertical_speed(actor)=surface_height(actor)>0?next.velocity:0;
    }
    // 跳到一半停在栏杆上时托住角色，走离栏杆后再自然落地。
    if(previous_height>=1.&&surface_height(actor)<1.){
        const auto foot=surface_meters(actor.pose.p,config_.radius);
        for(const auto& hit:cells_.range_candidates(actor.pose.p,max_obstacle_radius_+config_.player_radius_m,layer(Layer::scenery))){
            const auto i=hit.payload;
            if(!yard_fences_[i])continue;
            const auto* o=obstacles_.data()+4*i;
            const Vec3 delta{foot.x-o[0],foot.y-o[1],foot.z-o[2]};
            const double clearance=o[3]+config_.player_radius_m;
            if(dot(delta,delta)<clearance*clearance){
                surface_height(actor)=1.;surface_vertical_speed(actor)=0;break;
            }
        }
    }
    sync_surface_motion(actor);
}
}
