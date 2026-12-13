#include "nautilus/ecs/systems/world_system.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>

namespace nautilus {
bool WorldSystem::water_at(Vec3 p)const{
    const auto s=planet_.surface(p);return s==NAUTILUS_WATER||s==NAUTILUS_RIVER;
}
void WorldSystem::init_resources(){
    // 出生区保留近处两种资源，其余按 Seed 随机分布。
    const double x[]={1.7,-1.7,6,-6},z[]={.8,.8,3,3};
    std::mt19937 rng(planet_.seed()^0x4c957f2dU);
    auto rand=[&]{return double(rng())/4294967296.;};
    resources_.reserve(NAUTILUS_GENERATED_RESOURCES);
    for(std::size_t i=0;i<NAUTILUS_STARTER_RESOURCES;++i){
        const double jitter=(rand()-.5)*.35;
        const uint32_t kind=i%2?NAUTILUS_STONE:NAUTILUS_WOOD;
        resources_.push_back({place(x[i]+jitter,z[i],config_.radius).p,0,kind,0,0});
    }
    for(uint32_t attempts=0;resources_.size()<NAUTILUS_GENERATED_RESOURCES&&attempts<20000;++attempts){
        const double y=2*rand()-1,a=2*std::numbers::pi*rand(),w=std::sqrt(std::max(0.,1-y*y));
        const Vec3 p{w*std::cos(a),y,w*std::sin(a)};
        if(y>.85||water_at(p)||distance(p,rock_)<2||
           std::any_of(resources_.begin(),resources_.end(),[&](const auto& node){return distance(p,node.p)<3;}))continue;
        const auto kind=resources_.size()-NAUTILUS_STARTER_RESOURCES/2<planet_.ecosystem().wood_nodes?NAUTILUS_WOOD:NAUTILUS_STONE;
        resources_.push_back({p,0,static_cast<uint32_t>(kind),0,0});
    }
    if(resources_.size()!=NAUTILUS_GENERATED_RESOURCES)throw std::runtime_error("无法生成足够的陆地资源点");
}
void WorldSystem::update_ecology(){
    actors_.each<CharacterState,MotionState>([&](const ActorRuntime&,CharacterState& character,const MotionState& motion){
        auto& collection=character.collection;
        if(collection.complete())return;
        const auto p=motion.pose.p;
        if(!collection.contains(NAUTILUS_FOUND_RABBIT|NAUTILUS_FOUND_BEAST)){
            for(auto i:spatial_system_.actors_near(p,config_.reach,actors_.size())){
                const auto& other=actors_[i];
                if(other.profile.discovery&&other.present()&&distance(p,other.pose.p)<=config_.reach)
                    collection.discover(other.profile.discovery);
            }
        }
        if(water_at(p))collection.discover(NAUTILUS_FOUND_WATER);
        if(planet_.surface(p)==NAUTILUS_MOUNTAIN)collection.discover(NAUTILUS_FOUND_MOUNTAIN);
    });
}
nautilus_planet_state WorldSystem::planet_state(uint32_t weather,uint32_t collection_mask)const{
    return {planet_.style(),planet_.seed(),1,static_cast<uint32_t>(resources_.size()),weather,collection_mask,
        NAUTILUS_TERRAIN_WIDTH,NAUTILUS_TERRAIN_HEIGHT,planet_.type_id()};
}
}
