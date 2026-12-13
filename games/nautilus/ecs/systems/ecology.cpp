#include "nautilus/ecs/systems/world_system.hpp"

namespace nautilus {
bool WorldSystem::water_at(Vec3 p)const{
    const auto s=planet_.surface(p);return s==NAUTILUS_WATER||s==NAUTILUS_RIVER;
}
void WorldSystem::observe(CharacterState& character,uint32_t discovery){
    if(character.collection.discover(discovery)==gamekit::objective::Update::invalid)return;
    auto& seen=observed_[character.id];
    if(seen&discovery)return;
    seen|=discovery;
    surveys_.push_back({character.id,discovery});
}
void WorldSystem::update_ecology(){
    actors_.each<CharacterState,MotionState>([&](const ActorRuntime&,CharacterState& character,const MotionState& motion){
        // 图鉴随角色旅行，当前天体仍需独立观察。场景重载由宿主按事实键去重。
        const auto seen=observed_[character.id]&character.collection.capture().found;
        constexpr auto animals=NAUTILUS_FOUND_RABBIT|NAUTILUS_FOUND_BEAST;
        constexpr auto all=animals|NAUTILUS_FOUND_WATER|NAUTILUS_FOUND_MOUNTAIN;
        if((seen&all)==all)return;
        const auto p=motion.pose.p;
        if((seen&animals)!=animals){
            for(auto i:spatial_system_.actors_near(p,config_.reach,actors_.size())){
                const auto& other=actors_[i];
                if(other.profile.discovery&&other.present()&&distance(p,other.pose.p)<=config_.reach)
                    observe(character,other.profile.discovery);
            }
        }
        if(water_at(p))observe(character,NAUTILUS_FOUND_WATER);
        if(planet_.surface(p)==NAUTILUS_MOUNTAIN)observe(character,NAUTILUS_FOUND_MOUNTAIN);
    });
}
nautilus_planet_state WorldSystem::planet_state(uint32_t weather,uint32_t collection_mask)const{
    return {planet_.style(),planet_.seed(),1,static_cast<uint32_t>(resources_.size()),weather,collection_mask,
        NAUTILUS_TERRAIN_WIDTH,NAUTILUS_TERRAIN_HEIGHT,planet_.type_id()};
}
}
