#include "nautilus/ecs/systems/spatial_system.hpp"
#include <stdexcept>
namespace nautilus {
void SpatialSystem::rebuild(const ActorWorld& actors,std::span<const nautilus_bush> bushes,std::span<const nautilus_resource> resources){
    if(!cells_.apply_config({scheduler_.config().cell_m,scheduler_.config().spatial_index}))
        throw std::runtime_error("空间网格配置无效");
    cells_.clear(Layer::actor);cells_.clear(Layer::nest);cells_.clear(Layer::bush);cells_.clear(Layer::resource);
    sync_actors(actors);
    for(size_t i=0;i<bushes.size();++i)cells_.put(bushes[i].id,bushes[i].p,Layer::bush,i);
    for(size_t i=0;i<resources.size();++i)cells_.put(resources[i].id,resources[i].p,Layer::resource,i);
    invalidate_obstacles();
}
void SpatialSystem::sync_actors(const ActorWorld& actors){
    // 角色插入或离场可能使数组位置变化，按实体编号更新映射，保留未移动的格。
    observers_.clear();
    for(size_t i=0;i<actors.size();++i)register_actor(actors[i],i);
}
void SpatialSystem::register_actor(const ActorRuntime& actor,size_t slot){
    cells_.put(actor.id,actor.pose.p,Layer::actor,slot);
    cells_.put(SceneLayers::anchor|actor.id,actor.spawn.nest.p,Layer::nest,slot);
    if(actor.character||actor.player_controlled())observers_.push_back(slot);
}
void SpatialSystem::remove_actor(ActorId id){
    cells_.erase(id);
    cells_.erase(SceneLayers::anchor|id);
}
void SpatialSystem::update_actor(const ActorWorld& actors,const ActorRuntime& actor){
    cells_.put(actor.id,actor.pose.p,Layer::actor,actors.index_of(actor.id).value());
}
std::vector<size_t> SpatialSystem::nearby(Layer type,Vec3 p,double range,size_t count)const{
    std::vector<size_t> result;
    if(cells_.size(type)!=count)throw std::logic_error("空间索引与场景数量不一致");
    for(auto& e:cells_.range_candidates(p,range,layer(type)))result.push_back(e.payload);
    profiler_.query(result.size(),count);
    return result;
}
std::span<const double> SpatialSystem::local_obstacles(Vec3 from,Vec3 to,double padding,std::vector<double>& scratch,double height)const noexcept{
    const auto append=[&](size_t id){
        if(height>=1.0&&id<yard_fences_.size()&&yard_fences_[id])return;
        scratch.insert(scratch.end(),obstacles_.begin()+id*4,obstacles_.begin()+id*4+4);
    };
    try{
        scratch.clear();
        if(obstacles_dirty_){
            // 当前固定步的碰撞缓存尚未刷新，沿用整份旧几何，不能用新下标回查。
            if(height<1.)return obstacles_;
            for(size_t i=0;i<obstacles_.size()/4;++i)append(i);
            return scratch;
        }
        from=surface_meters(from,config_.radius);to=surface_meters(to,config_.radius);
        const double pad=padding+max_obstacle_radius_+1e-7;
        auto hits=cells_.box_candidates({std::min(from.x,to.x)-pad,std::min(from.y,to.y)-pad,std::min(from.z,to.z)-pad},
            {std::max(from.x,to.x)+pad,std::max(from.y,to.y)+pad,std::max(from.z,to.z)+pad},
            layer(Layer::scenery)|layer(Layer::resource)|layer(Layer::building));
        // 保持原有几何顺序，碰撞结果不依赖哈希桶遍历顺序。
        for(auto kind:{Layer::scenery,Layer::resource,Layer::building}){
            const size_t offset=kind==Layer::scenery?0:kind==Layer::resource?scenery_count_:scenery_count_+resource_count_;
            for(const auto& hit:hits)if(hit.layer==kind)append(offset+hit.payload);
        }
        profiler_.query(hits.size(),obstacles_.size()/4);
        return scratch;
    }catch(...){profiler_.query(obstacles_.size()/4,obstacles_.size()/4);return obstacles_;}
}
}
