#include "nautilus/actor/actor_prediction.hpp"
#include <algorithm>
#include <utility>
#include <stdexcept>

namespace nautilus {
ActorPrediction::ActorPrediction(const Config& config,const WeaponSystem& weapons,const AbilitySystem& abilities,
    ActionPolicies policies,StatusRules status,ActorSpatialRules spatial)
    :actions_(config,actors_,access(),weapons,abilities,policies,status,
        {nullptr,nullptr,nullptr,[](void*,uint32_t){}},spatial){}
void ActorPrediction::restore(ActorPredictionState state){
    if(!state.actor.id||!state.actor.control||state.actor.character)
        throw std::invalid_argument("invalid local prediction state");
    facts_=std::move(state.facts);worn_items_=state.worn_items;worn_gears_=state.worn_gears;items_=std::move(state.items);
    if(actor().id==state.actor.id)actor()=std::move(state.actor);
    else{
        ActorRegistry next(1);next.assign_id(0,state.actor.id);next[0]=std::move(state.actor);
        actors_=std::move(next);targets_.clear();
    }
}
void ActorPrediction::sync_targets(std::span<const PredictedTargetFact> visible){
    const auto self=actor().id;
    if(!self)throw std::logic_error("prediction state not restored");
    std::unordered_map<ActorId,bool> known;
    known.reserve(visible.size());
    bool same=true;
    for(const auto& row:visible){
        if(!row.id||row.id==self)continue;
        if(!known.emplace(row.id,row.attackable&&row.mode!=NAUTILUS_REST).second)
            throw std::invalid_argument("duplicate predicted target");
        if(!actors_.index_of(row.id))same=false;
    }
    const auto update=[](ActorRuntime& remote,const PredictedTargetFact& row){
        remote.id=row.id;remote.kind=row.kind;remote.mode=row.mode;
        remote.controller={ControllerKind::none,0,0};
        static_cast<MotionBodyState&>(remote)=row.body;
    };
    if(same&&actors_.size()==known.size()+1){
        for(const auto& row:visible)if(row.id&&row.id!=self)
            update(actors_[*actors_.index_of(row.id)],row);
    }else{
        ActorRegistry next(1);next.assign_id(0,self);
        for(const auto& row:visible)if(row.id&&row.id!=self){
            ActorRuntime remote;update(remote,row);next.append(std::move(remote));
        }
        next[0]=std::move(actor());actors_=std::move(next);
    }
    targets_=std::move(known);
}
void ActorPrediction::set_world_query(ActorWorldQuery world) noexcept{
    world.partial_world=true;actions_.set_world_query(world);
}
void ActorPrediction::step(const ActorMotionPort& motion,ActorWorldQuery world){
    world.partial_world=true;
    auto& a=actor();
    if(!a.control)return;
    a.control->results_.clear();
    if(facts_.alive)simulation_.step(std::span<ActorRuntime>(&a,1),actions_,{motion,world,{}});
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
                return static_cast<gamekit::composition::Slot>(row==items_.end()?uint32_t(NAUTILUS_SLOT_COUNT):row->slot);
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
