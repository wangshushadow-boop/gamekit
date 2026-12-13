#include "nautilus/ecs/world/actor_prediction.hpp"
#include "nautilus/entity_types.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <stdexcept>

namespace nautilus {
namespace {
// 预测只校验各参考系共有的约束，球面法线与切向关系由地表快照解码器检查。
bool valid_body(const MotionBodyState& body) noexcept {
    const auto finite=[](Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
    return body.support.contact<=MotionContact::detached&&finite(body.pose.p)&&valid_unit(body.pose.f)&&finite(body.frame_offset_m)&&finite(body.frame_velocity_mps)&&
           finite(body.support.anchor_m)&&finite(body.support.launch_axis)&&
           (!body.requested_launch_velocity||finite(*body.requested_launch_velocity));
}
}
bool ActorPredictionState::valid()const{
    if(!actor.id||actor.id>max_entity_id||!actor.player_controlled()||actor.character||
       !actor.control||!actor.combat||!valid_body(actor))return false;
    const auto& combat=*actor.combat;
    const auto valid_target=[&](ActorId id){return id==UINT64_MAX||(id<=max_entity_id&&id!=actor.id);};
    if(!valid_target(combat.attack_press_target_)||!valid_target(combat.attack_released_target_)||
       (!combat.attack_input_held_&&combat.attack_press_target_)||
       (!combat.attack_release_pending_&&combat.attack_released_target_)||
       (combat.attack_release_pending_&&actor.action.state.body().id()!=NAUTILUS_ATTACK_PRESS))return false;
    const auto nonnegative=[](float value){return std::isfinite(value)&&value>=0;};
    if(!nonnegative(facts.stamina)||!nonnegative(facts.max_stamina)||facts.stamina>facts.max_stamina+.001||
       !nonnegative(facts.movement_speed_mps)||items.size()>4096)return false;

    // 预测行只接受本次投影内的装备事实。不能用上一帧的物品补齐悬空引用。
    std::unordered_map<uint64_t,const ActorItemFact*> by_id;
    by_id.reserve(items.size());
    for(const auto& item:items){
        if(!item.id||!item.gear||item.slot>=NAUTILUS_SLOT_COUNT||!by_id.emplace(item.id,&item).second)return false;
    }
    for(size_t slot=0;slot<worn_items.size();++slot){
        if(!worn_items[slot]&&!worn_gears[slot])continue;
        const auto row=by_id.find(worn_items[slot]);
        if(row==by_id.end()||row->second->slot!=slot||row->second->gear!=worn_gears[slot])return false;
    }
    for(auto id:actor.quickslots())if(id&&!by_id.contains(id))return false;
    return !actor.action.pending_item||by_id.contains(actor.action.pending_item);
}

ActorPrediction::ActorPrediction(const Config& config,const WeaponSystem& weapons,const AbilitySystem& abilities,
    ActionPolicies policies,StatusRules status,ActorSpatialRules spatial,ActorPredictionState initial)
    :actions_(config,actors_,access(),weapons,abilities,policies,status,
        {nullptr,nullptr,nullptr,[](void*,uint32_t){}},spatial){restore(std::move(initial));}
void ActorPrediction::restore(ActorPredictionState state){
    if(!state.valid())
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
    if(actors_.structure_locked())throw std::logic_error("固定步期间不可替换预测目标");
    const auto self=actor().id;
    std::unordered_map<ActorId,bool> known;
    known.reserve(visible.size());
    bool same=true;
    for(const auto& row:visible){
        if(row.id==self)continue;
        if(!row.id||row.id>max_entity_id||row.kind>NAUTILUS_APPEARANCE_BEAST||
           row.mode>NAUTILUS_RETURN||!valid_body(row.body))throw std::invalid_argument("invalid predicted target");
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
            // 只投影已知物品的穿戴槽，不提交库存交易或属性变更。
            [this](ActorId id,uint64_t item,int32_t slot)->nautilus_error{
                if(id!=actor().id||(slot!=NAUTILUS_SLOT_MAIN_HAND&&slot!=NAUTILUS_SLOT_OFF_HAND))return NAUTILUS_DENIED;
                const auto row=std::find_if(items_.begin(),items_.end(),[&](const auto& x){return x.id==item;});
                if(row==items_.end())return NAUTILUS_NOT_READY;
                if(row->slot!=static_cast<uint32_t>(slot))return NAUTILUS_DENIED;
                worn_items_[row->slot]=item;
                worn_gears_[row->slot]=row->gear;
                return NAUTILUS_OK;
            },
            [this](ActorId source,ActorId target)->std::optional<bool>{
                if(source!=actor().id||!facts_.alive)return false;
                const auto t=targets_.find(target);
                if(t==targets_.end())return std::nullopt;
                return t->second;
            }
        };
    }
}
