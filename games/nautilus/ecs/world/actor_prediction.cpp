#include "nautilus/ecs/world/actor_prediction.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <stdexcept>

namespace nautilus {
namespace {
// 预测只校验各参考系共有的约束，球面法线与切向关系由地表快照解码器检查。
bool valid_body(const MotionBodyState& body) noexcept {
    const auto finite=[](Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    return finite(body.pose.p)&&valid_unit(body.pose.f)&&finite(body.frame_offset_m)&&finite(body.frame_velocity_mps)&&
           finite(body.support.anchor_m)&&finite(body.support.launch_axis)&&
           (!body.requested_launch_velocity||finite(*body.requested_launch_velocity));
}
}
ActorPrediction::ActorPrediction(const Config& config,const WeaponSystem& weapons,const AbilitySystem& abilities,
    ActionPolicies policies,StatusRules status,ActorSpatialRules spatial,ActorPredictionState initial)
    :actions_(config,actors_,access(),weapons,abilities,policies,status,
        {nullptr,nullptr,nullptr,[](void*,uint32_t){}},spatial){restore(std::move(initial));}
void ActorPrediction::restore(ActorPredictionState state){
    if(!state.actor.id||!state.actor.control||state.actor.character||!valid_body(state.actor))
        throw std::invalid_argument("invalid local prediction state");
    if(actors_.size()&&actor().id==state.actor.id){
        if(!actors_.replace(0,std::move(state.actor)))throw std::invalid_argument("invalid prediction identity");
    }else{
        ActorWorld::Snapshot next;
        next.push_back(std::move(state.actor));
        if(!actors_.restore(std::move(next)))throw std::invalid_argument("invalid prediction identity");
        targets_.clear();
    }
    facts_=std::move(state.facts);worn_items_=state.worn_items;worn_gears_=state.worn_gears;items_=std::move(state.items);
}
void ActorPrediction::sync_targets(std::span<const PredictedTargetFact> visible){
    const auto self=actor().id;
    std::unordered_map<ActorId,bool> known;
    known.reserve(visible.size());
    bool same=true;
    for(const auto& row:visible){
        if(!row.id||row.id==self)continue;
        if(!valid_body(row.body))throw std::invalid_argument("invalid predicted target motion");
        if(!known.emplace(row.id,row.attackable&&row.mode!=NAUTILUS_REST).second)
            throw std::invalid_argument("duplicate predicted target");
        if(!actors_.find(row.id))same=false;
    }
    const auto update=[](ActorRuntime& remote,const PredictedTargetFact& row){
        remote.profile.appearance=row.kind;remote.behavior.mode=row.mode;
        static_cast<MotionBodyState&>(remote)=row.body;
    };
    if(same&&actors_.size()==known.size()+1){
        for(const auto& row:visible)if(row.id&&row.id!=self)
            update(*actors_.find(row.id),row);
    }else{
        ActorWorld next;
        ActorWorld::Snapshot rows;
        rows.reserve(known.size()+1);
        rows.emplace_back(self);
        for(const auto& row:visible)if(row.id&&row.id!=self)update(rows.emplace_back(row.id),row);
        if(!next.restore(std::move(rows)))throw std::invalid_argument("invalid prediction targets");
        // 全部目标验证完毕后才转移不可复制的本机组件。
        if(!next.replace(0,std::move(actor())))throw std::logic_error("invalid prediction controller");
        actors_=std::move(next);
    }
    targets_=std::move(known);
}
void ActorPrediction::set_world_query(ActorWorldQuery world) noexcept{
    world.partial_world=true;actions_.set_world_query(world);
}
void ActorPrediction::step(const ActorMotionPort& motion,ActorWorldQuery world){
    if(!motion.submit)throw std::invalid_argument("预测缺少运动提交端口");
    world.partial_world=true;
    auto& a=actor();
    a.control->results_.clear();
    if(facts_.alive)simulation_.step(actors_,actions_,{motion,world,{}},nullptr,a.id);
}
ActionAccess ActorPrediction::access(){
        return {
            [this](ActorId id)->std::optional<ActionActorFacts>{if(id==actor().id)return facts_;return {};},
            [this](ActorId id,float delta){
                if(id!=actor().id||!facts_.alive)return false;
                facts_.stamina=std::clamp(facts_.stamina+delta,0.f,facts_.max_stamina);return true;
            },
            [this](ActorId id,uint32_t slot){return id==actor().id&&slot<worn_gears_.size()?worn_gears_[slot]:0u;},
            [this](ActorId id,uint32_t slot){return id==actor().id&&slot<worn_items_.size()?worn_items_[slot]:uint64_t{0};},
            [this](ActorId id,uint64_t item){
                if(id!=actor().id||!item)return 0u;
                const auto row=std::find_if(items_.begin(),items_.end(),[&](const auto& x){return x.id==item;});
                return row==items_.end()?0u:row->gear;
            },
            [this](uint32_t gear){
                const auto row=std::find_if(items_.begin(),items_.end(),[&](const auto& x){return x.gear==gear+1;});
                return row==items_.end()?uint32_t(NAUTILUS_SLOT_COUNT):row->slot;
            },
            // 换装真正提交及世界效果仍只由权威执行。
            [](ActorId,uint64_t,int32_t)->nautilus_error{return NAUTILUS_NOT_READY;},
            [this](ActorId source,ActorId target)->std::optional<bool>{
                if(source!=actor().id||!facts_.alive)return false;
                const auto t=targets_.find(target);
                if(t==targets_.end())return std::nullopt;
                return t->second;
            }
        };
    }
}
