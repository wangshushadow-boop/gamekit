#include "nautilus/nautilus_game.hpp"
#include "gamekit/spatial/navigation.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nautilus {
double Game::building_radius(uint32_t kind) const noexcept{
    return kind==NAUTILUS_BENCH?config_.bench_radius_m:config_.cabin_radius_m;
}
double Game::resource_radius(uint32_t kind) const noexcept{
    return kind==NAUTILUS_WOOD?config_.tree_radius_m:config_.rock_radius_m;
}
void Game::init_scenery(){
    const auto& c=config_;
    auto add=[&](Vec3 p,uint32_t kind,double radius){scenery_.push_back({p,radius,kind,0});};
    add(home_,NAUTILUS_SCENERY_HOUSE,c.house_radius_m);
    add(rock_,NAUTILUS_SCENERY_ROCK,c.rock_radius_m);
    auto clear=[&](Vec3 p,double radius){
        if(water_at(p)||distance(p,Pose{}.p)<radius+c.player_radius_m+.6)return false;
        for(const auto& s:scenery_)if(distance(p,s.p)<radius+s.radius_m+.1)return false;
        for(const auto& n:resources_)if(distance(p,n.p)<radius+resource_radius(n.kind)+.1)return false;
        for(const auto& b:bushes_)if(distance(p,b.p)<radius+.55)return false;
        return true;
    };
    // 原装饰布局迁入业务层；禁止实体互相重叠，预留出生区和采集空间。
    const auto fixed=[&](double x,double z,uint32_t kind,double r){
        const auto p=place(x,z,c.radius).p;if(clear(p,r))add(p,kind,r);
    };
    fixed(-5,-3.2,NAUTILUS_SCENERY_TABLE,c.table_radius_m);
    fixed(-5.7,-3.2,NAUTILUS_SCENERY_CHAIR,c.chair_radius_m);
    fixed(4,2,NAUTILUS_SCENERY_SHIP,c.ship_radius_m);
    const auto style=planet_.style();
    if(c.radius>=90.){
        for(int i=0;i<32;++i){
            const double angle=(planet_.seed()%360)*std::numbers::pi/180+i*2.399963;
            const double range=14.+(i*7)%36;
            const auto p=place(range*std::cos(angle),range*std::sin(angle),c.radius).p;
            if(i%12==0&&clear(p,c.house_radius_m))add(p,NAUTILUS_SCENERY_HOUSE,c.house_radius_m);
            else if(clear(p,c.tree_radius_m)){
                const auto tree=style==NAUTILUS_DESERT?NAUTILUS_SCENERY_DRY_TREE:style==NAUTILUS_SNOW?NAUTILUS_SCENERY_PINE:NAUTILUS_SCENERY_TREE;
                add(p,tree,c.tree_radius_m);
            }
        }
    }
    const auto count=static_cast<uint32_t>(std::clamp(290.*(c.radius/30.)*(c.radius/30.),290.,1200.));
    for(uint32_t i=0;i<count;++i){
        const double y=1-2*(i+.5)/count,a=i*2.399963+(planet_.seed()%360)*std::numbers::pi/180,w=std::sqrt(1-y*y);
        const Vec3 p{std::cos(a)*w,y,std::sin(a)*w};
        if(std::acos(y)*c.radius<8.||(style==NAUTILUS_DESERT&&i%3!=0))continue;
        if(c.radius>60&&i%57==0&&planet_.surface(p)==NAUTILUS_LAND&&clear(p,c.house_radius_m)){
            add(p,NAUTILUS_SCENERY_HOUSE,c.house_radius_m);
            continue;
        }
        const bool stone=i%4==0||planet_.surface(p)==NAUTILUS_MOUNTAIN;
        const auto kind=stone?NAUTILUS_SCENERY_ROCK:style==NAUTILUS_DESERT?NAUTILUS_SCENERY_DRY_TREE:
            style==NAUTILUS_SNOW?NAUTILUS_SCENERY_PINE:i%2?NAUTILUS_SCENERY_TREE:NAUTILUS_SCENERY_TREE_ALT;
        const auto radius=stone?c.rock_radius_m:c.tree_radius_m;
        if(clear(p,radius))add(p,kind,radius);
    }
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
    const Vec3 a{line[0],line[1],line[2]}, b{line[3],line[4],line[5]};
    const Vec3 d{b.x-a.x,b.y-a.y,b.z-a.z};
    const auto len2=dot(d,d);
    constexpr double epsilon=1e-10;
    for(uint32_t n=0;n<count;++n){
        const auto* s=spheres+4*n;
        const Vec3 v{a.x-s[0],a.y-s[1],a.z-s[2]}, end{b.x-s[0],b.y-s[1],b.z-s[2]};
        const double r=radius>0?2*radius*std::sin((s[3]+margin)/(2*radius)):s[3]+margin;
        const auto start2=dot(v,v),end2=dot(end,end);
        const auto t=len2>0?std::clamp(-dot(v,d)/len2,0.,1.):0.;
        const Vec3 closest{v.x+d.x*t,v.y+d.y*t,v.z+d.z*t};
        const auto near2=dot(closest,closest);
        if(escape&&start2<r*r&&end2>start2+epsilon&&near2>=start2-epsilon)continue;
        if(near2<r*r-epsilon)return 1;
    }
    return 0;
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
void Game::refresh_obstacles(){
    if(scheduler_.config().dirty_obstacles&&!obstacles_dirty_)return;
    profiler_.rebuild();
    obstacles_.clear();max_obstacle_radius_=0;
    obstacle_index_.clear(scheduler_.config().cell_m);
    obstacles_.reserve(4*(scenery_.size()+resources_.size()+buildings_.size()));
    const auto add=[&](Vec3 p,double r){
        p=scale(p,config_.radius);
        if(scheduler_.config().spatial_index)obstacle_index_.update(obstacles_.size()/4,p);
        max_obstacle_radius_=std::max(max_obstacle_radius_,r);
        obstacles_.insert(obstacles_.end(),{p.x,p.y,p.z,r});
    };
    for(const auto& s:scenery_)add(s.p,s.radius_m);
    // 资源冷却不改变足迹；建造和拆除在动作处理后同一固定步生效。
    for(const auto& r:resources_)add(r.p,resource_radius(r.kind));
    for(const auto& b:buildings_)add(b.p,building_radius(b.kind));
    obstacles_dirty_=false;
}
bool Game::visible(Vec3 from,Vec3 to) const noexcept {
    std::vector<double> scratch;
    const auto shapes=local_obstacles(from,to,0,scratch);
    return !blocked(spatial_query_,shapes,config_.radius,from,to,0,false);
}
bool Game::can_approach(Vec3 from,Vec3 goal) const noexcept {
    // 只表示目标近旁或存在局部可行步，不冒充全局可达性。
    if(distance(from,goal)<=1)return true;
    Pose probe{from,toward(from,goal)};
    // AI 探测只读，不调用实际运动执行器。
    std::vector<double> scratch;
    const auto shapes=local_obstacles(from,from,.08+3*config_.player_radius_m,scratch);
    const SurfaceNavigation nav(spatial_query_,shapes,config_.radius,false);
    return !nav.move({point(scale(probe.p,config_.radius)),point(probe.f),.08,config_.player_radius_m,true}).blocked;
}
bool Game::move_pose(Pose& pose,double distance_m,bool avoid,bool slide) const noexcept {
    // 所有局部步、绕障探针和侧滑均在最大行程+探测余量内；保留原始障碍顺序。
    std::vector<double> scratch;
    const auto shapes=local_obstacles(pose.p,pose.p,std::abs(distance_m)+3*config_.player_radius_m+.08,scratch);
    if(surface_motion_){
        const gamekit_surface_motion_request request{{pose.p.x,pose.p.y,pose.p.z},
            {pose.f.x,pose.f.y,pose.f.z},distance_m,config_.radius,config_.player_radius_m,int32_t(avoid),int32_t(slide)};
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
    const auto result=nav.move({point(scale(pose.p,config_.radius)),point(pose.f),distance_m,config_.player_radius_m,avoid});
    if(std::abs(result.travelled_m)>1e-9)
        pose={scale(vector(result.position),1/config_.radius),vector(result.forward)};
    return !result.blocked;
}
}
