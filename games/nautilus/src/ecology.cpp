#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>

namespace nautilus {
bool Game::water_at(Vec3 p)const{
    const auto s=planet_.surface(p);return s==NAUTILUS_WATER||s==NAUTILUS_RIVER;
}
void Game::init_resources(){
    // 出生区保留近处两种资源，其余按 Seed 随机分布。
    const double x[]={1.7,-1.7,6,-6},z[]={.8,.8,3,3};
    std::mt19937 rng(planet_.seed()^0x4c957f2dU);
    auto rand=[&]{return double(rng())/4294967296.;};
    resources_.reserve(NAUTILUS_GENERATED_RESOURCES);
    for(std::size_t i=0;i<NAUTILUS_STARTER_RESOURCES;++i){
        const double jitter=(rand()-.5)*.35;
        const uint32_t kind=i%2?NAUTILUS_STONE:NAUTILUS_WOOD;
        resources_.push_back({place(x[i]+jitter,z[i],config_.radius).p,0,kind,0});
    }
    for(uint32_t attempts=0;resources_.size()<NAUTILUS_GENERATED_RESOURCES&&attempts<20000;++attempts){
        const double y=2*rand()-1,a=2*std::numbers::pi*rand(),w=std::sqrt(std::max(0.,1-y*y));
        const Vec3 p{w*std::cos(a),y,w*std::sin(a)};
        if(y>.85||water_at(p)||distance(p,rock_)<2||
           std::any_of(resources_.begin(),resources_.end(),[&](const auto& node){return distance(p,node.p)<3;}))continue;
        const auto kind=resources_.size()-2<planet_.wood_nodes()?NAUTILUS_WOOD:NAUTILUS_STONE;
        resources_.push_back({p,0,static_cast<uint32_t>(kind),0});
    }
    if(resources_.size()!=NAUTILUS_GENERATED_RESOURCES)throw std::runtime_error("无法生成足够的陆地资源点");
}
uint32_t Game::weather()const noexcept{return environment_.state.type;}
void Game::set_time(uint64_t tick)noexcept{
    universe_tick_=tick;
    environment_=scheduler_.config().cache_weather?weather_schedule_.at(tick):weather_at(climate_,planet_.seed(),planet_id_,tick);
}
void Game::spawn_wildlife(){
    // 单独随机流，保证同 Seed 的出生点一致且不改变战斗随机序列。
    std::mt19937 rng(planet_.seed()^0x739a5d21u);
    auto random=[&](){return double(rng())/4294967296.;};
    const auto safe=[&](Vec3 p){
        if(water_at(p)||distance(p,Pose{}.p)<12)return false;
        for(const auto& a:actors_)if(distance(p,a.nest.p)<3)return false;
        for(const auto& s:scenery_)if(distance(p,s.p)<s.radius_m+config_.player_radius_m+.2)return false;
        for(const auto& r:resources_)if(distance(p,r.p)<resource_radius(r.kind)+config_.player_radius_m+.2)return false;
        for(const auto& b:bushes_)if(distance(p,b.p)<1)return false;
        return true;
    };
    auto spawn=[&](uint32_t kind,uint32_t count){
        for(uint32_t i=0;i<count;++i){
            const auto before=actors_.size();
            for(uint32_t attempt=0;attempt<4096;++attempt){
                const auto phi=2*std::numbers::pi*random();
                // 每类至少一只在出生区外围，其余均匀分布于陆地。
                double theta;
                if(i==0&&attempt<512)theta=(12+8*random())/config_.radius;
                else if(config_.radius>=90.&&i<=count/2&&attempt<512)theta=(25+45*random())/config_.radius;
                else theta=std::acos(2*random()-1);
                const Vec3 p{std::sin(theta)*std::cos(phi),std::cos(theta),std::sin(theta)*std::sin(phi)};
                if(!safe(p))continue;
                ActorRuntime a;a.kind=kind;a.pose=a.nest={p,toward(p,Pose{}.p)};a.id=create_actor(kind);
                actors_.append(std::move(a));break;
            }
            if(actors_.size()==before)throw std::runtime_error("星球可用出生空间不足");
        }
    };
    spawn(NAUTILUS_RABBIT,config_.wild_rabbits);
    spawn(NAUTILUS_BEAST,config_.wild_beasts);
}
void Game::update_ecology(){
    const auto p=actors_[0].pose.p;
    for(auto i:spatial_system_.actors_near(p,config_.reach,actors_.size()))if(i&&actors_[i].kind!=NAUTILUS_PLAYER&&distance(p,actors_[i].pose.p)<=config_.reach)
        collection_mask_|=actors_[i].kind==NAUTILUS_RABBIT?NAUTILUS_FOUND_RABBIT:NAUTILUS_FOUND_BEAST;
    if(water_at(p))collection_mask_|=NAUTILUS_FOUND_WATER;
    if(planet_.surface(p)==NAUTILUS_MOUNTAIN)collection_mask_|=NAUTILUS_FOUND_MOUNTAIN;
}
nautilus_planet_state Game::planet_state()const{
    return {planet_.style(),planet_.seed(),1,static_cast<uint32_t>(resources_.size()),weather(),collection_mask_,
        NAUTILUS_TERRAIN_WIDTH,NAUTILUS_TERRAIN_HEIGHT};
}
}
