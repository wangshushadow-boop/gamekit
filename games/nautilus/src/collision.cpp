#include "nautilus/nautilus_game.hpp"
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
    for(uint32_t i=0;i<290;++i){
        const double y=1-2*(i+.5)/290,a=i*2.399963+(planet_.seed()%360)*std::numbers::pi/180,w=std::sqrt(1-y*y);
        const Vec3 p{std::cos(a)*w,y,std::sin(a)*w};
        if(y>.966||(style==NAUTILUS_DESERT&&i%3!=0))continue;
        const bool stone=i%4==0||planet_.surface(p)==NAUTILUS_MOUNTAIN;
        const auto kind=stone?NAUTILUS_SCENERY_ROCK:style==NAUTILUS_DESERT?NAUTILUS_SCENERY_DRY_TREE:
            style==NAUTILUS_SNOW?NAUTILUS_SCENERY_PINE:i%2?NAUTILUS_SCENERY_TREE:NAUTILUS_SCENERY_TREE_ALT;
        const auto radius=stone?c.rock_radius_m:c.tree_radius_m;
        if(clear(p,radius))add(p,kind,radius);
    }
}
bool Game::obstacles_block(Vec3 from,Vec3 to) const noexcept{
    const auto blocked=[&](Vec3 p,double radius){
        const auto limit=std::cos((radius+config_.player_radius_m)/config_.radius);
        const auto next=dot(to,p);
        // 允许已重叠的角色沿远离障碍物方向退出；禁止继续深入。
        return next>limit&&next>dot(from,p)+1e-12;
    };
    for(const auto& s:scenery_)if(blocked(s.p,s.radius_m))return true;
    // 冷却仅影响是否可采集，实体始终占据同一足迹。
    for(const auto& r:resources_)if(blocked(r.p,resource_radius(r.kind)))return true;
    for(const auto& b:buildings_)if(blocked(b.p,building_radius(b.kind)))return true;
    return false;
}
void Game::move_player(double distance_m){
    auto& pose=actors_[0].pose;
    // 小步扫描球面路径，冲刺或更高移速也不能跳过细树干。
    const double max_step=std::min(.08,config_.player_radius_m*.5);
    while(std::abs(distance_m)>1e-9){
        const double step=std::clamp(distance_m,-max_step,max_step);
        auto next=pose;advance(next,step/config_.radius);
        if(obstacles_block(pose.p,next.p))break;
        pose=next;distance_m-=step;
    }
}
}
