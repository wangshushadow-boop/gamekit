#include "nautilus/systems/spatial_system.hpp"
#include <numeric>
namespace nautilus {
void SpatialSystem::rebuild(const ActorRegistry& actors,std::span<const nautilus_bush> bushes,std::span<const nautilus_resource> resources){
    const double cell=scheduler_.config().cell_m;
    rebuild_actors(actors);bush_index_.clear(cell);resource_index_.clear(cell);
    if(scheduler_.config().spatial_index){
        for(size_t i=0;i<bushes.size();++i)bush_index_.update(i,scale(bushes[i].p,config_.radius));
        for(size_t i=0;i<resources.size();++i)resource_index_.update(i,scale(resources[i].p,config_.radius));
    }
    invalidate_obstacles();
}
void SpatialSystem::rebuild_actors(const ActorRegistry& actors) noexcept{
    // 角色挂载变化不使静态地形和建筑碰撞失效。分配失败退回全量查询。
    actor_index_valid_=false;
    try{
        actor_index_.clear(scheduler_.config().cell_m);
        if(scheduler_.config().spatial_index)for(size_t i=0;i<actors.size();++i)
            actor_index_.update(i,scale(actors[i].pose.p,config_.radius));
        actor_index_valid_=true;
    }catch(...){}
}
void SpatialSystem::update_actor(const ActorRegistry& actors,const ActorRuntime& actor) noexcept{
    if(!scheduler_.config().spatial_index||!actor_index_valid_)return;
    const auto index=actors.index_of(actor.id);
    if(!index){actor_index_valid_=false;return;}
    try{actor_index_.update(*index,scale(actor.pose.p,config_.radius));}
    catch(...){actor_index_valid_=false;}
}
void SpatialSystem::append_bush(size_t index,Vec3 p) noexcept{
    if(scheduler_.config().spatial_index)try{bush_index_.update(index,scale(p,config_.radius));}catch(...){/* 数量不一致时退回全量查询 */}
}
std::vector<size_t> SpatialSystem::nearby(const SpatialHash& index,Vec3 p,double range,size_t count) const{
    std::vector<size_t> result;
    if(scheduler_.config().spatial_index&&index.size()==count&&(&index!=&actor_index_||actor_index_valid_)){
        // 弧长 >= 弦长，使用弧长作为 AABB 半径不会漏掉球面范围内对象。
        try{index.near(scale(p,config_.radius),range+1e-7,result);}
        catch(...){result.resize(count);std::iota(result.begin(),result.end(),size_t{0});}
    }else{result.resize(count);std::iota(result.begin(),result.end(),size_t{0});}
    profiler_.query(result.size(),count);
    return result;
}
std::span<const double> SpatialSystem::local_obstacles(Vec3 from,Vec3 to,double padding,std::vector<double>& scratch,double height) const noexcept{
    // 只在脚底越过院栏最高的柱帽时放行，墙体和其他障碍仍保留。
    const auto append=[&](size_t id){
        if(height>=1.0&&id<yard_fences_.size()&&yard_fences_[id])return;
        scratch.insert(scratch.end(),obstacles_.begin()+id*4,obstacles_.begin()+id*4+4);
    };
    if(!scheduler_.config().spatial_index||obstacle_index_.size()!=obstacles_.size()/4){
        if(height>=1.0){
            scratch.clear();
            for(size_t i=0;i<obstacles_.size()/4;++i)append(i);
            return scratch;
        }
        profiler_.query(obstacles_.size()/4,obstacles_.size()/4);return obstacles_;
    }
    try{
        from=scale(from,config_.radius);to=scale(to,config_.radius);
        const double pad=padding+max_obstacle_radius_+1e-7;
        std::vector<size_t> ids;
        obstacle_index_.query({std::min(from.x,to.x)-pad,std::min(from.y,to.y)-pad,std::min(from.z,to.z)-pad},
            {std::max(from.x,to.x)+pad,std::max(from.y,to.y)+pad,std::max(from.z,to.z)+pad},ids);
        scratch.clear();scratch.reserve(ids.size()*4);
        for(auto id:ids)append(id);
        profiler_.query(ids.size(),obstacles_.size()/4);
        return scratch;
    }catch(...){profiler_.query(obstacles_.size()/4,obstacles_.size()/4);return obstacles_;}
}
}
