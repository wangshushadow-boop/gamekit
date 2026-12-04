#include "nautilus/systems/world_system.hpp"
#include "gamekit/spatial/navigation.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nautilus {
void WorldSystem::init_scenery(){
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
}
