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
    // 旧星球固定四个点；新星球保留近处两种资源，其余按 Seed 随机分布。
    const double x[]={1.7,-1.7,6,-6},z[]={.8,.8,3,3};
    std::mt19937 rng(planet_.seed()^0x4c957f2dU);
    auto rand=[&]{return double(rng())/4294967296.;};
    resources_.reserve(NAUTILUS_GENERATED_RESOURCES);
    for(std::size_t i=0;i<NAUTILUS_RESOURCE_COUNT;++i){
        const double jitter=planet_.style()==NAUTILUS_LEGACY?0:(rand()-.5)*.35;
        resources_.push_back({place(x[i]+jitter,z[i],config_.radius).p,0,i%2?NAUTILUS_STONE:NAUTILUS_WOOD,0});
    }
    if(planet_.style()==NAUTILUS_LEGACY)return;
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
uint32_t Game::weather()const noexcept{
    if(external_weather_)return environment_.state.type;
    if(planet_.style()==NAUTILUS_LEGACY)return NAUTILUS_CLEAR;
    const auto phase=(static_cast<uint32_t>(weather_time_s_/30)+planet_.seed()%4)%4;
    if(phase!=2)return NAUTILUS_CLEAR;
    return planet_.style()==NAUTILUS_SNOW?NAUTILUS_SNOWFALL:planet_.style()==NAUTILUS_DESERT?NAUTILUS_SAND:NAUTILUS_RAIN;
}
void Game::update_ecology(double dt){
    weather_time_s_=std::fmod(weather_time_s_+dt,120.);
    const auto p=actors_[0].pose.p;
    if(distance(p,actors_[1].pose.p)<=config_.reach)collection_mask_|=NAUTILUS_FOUND_RABBIT;
    for(std::size_t i=2;i<actors_.size();++i)if(distance(p,actors_[i].pose.p)<=config_.reach)collection_mask_|=NAUTILUS_FOUND_BEAST;
    if(water_at(p))collection_mask_|=NAUTILUS_FOUND_WATER;
    if(planet_.surface(p)==NAUTILUS_MOUNTAIN)collection_mask_|=NAUTILUS_FOUND_MOUNTAIN;
}
nautilus_planet_state Game::planet_state()const{
    return {planet_.style(),planet_.seed(),1,static_cast<uint32_t>(resources_.size()),weather(),collection_mask_,
        NAUTILUS_TERRAIN_WIDTH,NAUTILUS_TERRAIN_HEIGHT,weather_time_s_};
}
nautilus_save_v4_header Game::save_v4()const{
    auto base=save_v3();base.base.base.version=4;const auto state=planet_state();
    nautilus_save_v4_header out{base,state.style,state.seed,state.generator_version,state.collection_mask,state.resource_count,0,weather_time_s_,{}};
    for(std::size_t i=NAUTILUS_RESOURCE_COUNT;i<resources_.size();++i)out.extra_resource_ready[i-NAUTILUS_RESOURCE_COUNT]=resources_[i].ready;
    return out;
}
bool Game::restore_planet(const nautilus_save_v4_header& s){
    if(s.base.base.base.version!=4||s.style!=planet_.style()||s.seed!=planet_.seed()||s.generator_version!=1||
       s.reserved||s.collection_mask>127||s.resource_count!=resources_.size()||
       !std::isfinite(s.weather_time_s)||s.weather_time_s<0||s.weather_time_s>=120)return false;
    for(std::size_t i=0;i<NAUTILUS_GENERATED_RESOURCES-NAUTILUS_RESOURCE_COUNT;++i){
        const auto ready=s.extra_resource_ready[i];
        if(!std::isfinite(ready)||ready<0||ready>config_.resource_regrow_s||
           (i+NAUTILUS_RESOURCE_COUNT>=resources_.size()&&ready!=0))return false;
    }
    for(std::size_t i=NAUTILUS_RESOURCE_COUNT;i<resources_.size();++i)resources_[i].ready=s.extra_resource_ready[i-NAUTILUS_RESOURCE_COUNT];
    weather_time_s_=s.weather_time_s;collection_mask_=s.collection_mask;return true;
}
}
