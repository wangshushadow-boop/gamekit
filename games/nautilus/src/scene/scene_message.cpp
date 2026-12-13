#include "nautilus/ecs/world/surface_scene.hpp"
#include <algorithm>
#include <type_traits>

namespace nautilus {
int32_t validate_cartesian_move(SceneKind kind,const input::Move& move) noexcept{
    if(!move.continuous||move.action||move.flags||move.target)return NAUTILUS_DENIED;
    if(!move.serial||!valid_input_direction(move.movement)||!valid_input_direction(move.facing)||
       (kind!=SceneKind::space&&move.movement.y!=0))return NAUTILUS_INVALID_ARGUMENT;
    return NAUTILUS_OK;
}
bool SceneRuntime::post(SceneMessage message){
    // 只有无资产副作用的连续输入可以延迟。队列满时给调用方施加背压。
    const auto* command=std::get_if<input::Command>(&message.body);
    if(!command||!message.sequence||inbox_.size()>=4096)return false;
    if(const auto* move=std::get_if<input::Move>(command)){
        if(kind()!=SceneKind::surface){
            if(validate_cartesian_move(kind(),*move)!=NAUTILUS_OK)return false;
        }else if(!move->serial||move->action||move->target||!move->continuous||move->flags>63||
                 !valid_input_direction(move->movement)||!valid_input_direction(move->facing))return false;
    }else if(kind()!=SceneKind::surface||!std::holds_alternative<input::Aim>(*command))return false;
    inbox_.push_back(std::move(message));
    return true;
}
void SceneRuntime::drain(){
    for(const auto& message:inbox_)execute(message);
    inbox_.clear();
}
void SceneRuntime::discard(uint64_t session){
    std::erase_if(inbox_,[&](const auto& m){return m.binding.session==session;});
}
int32_t SceneRuntime::dispatch(const SceneMessage& message){
    // 可靠请求需要立即确认，先执行同一场景中已接收的连续输入，防止乱序。
    drain();
    return execute(message);
}

int32_t SurfaceScene::execute(const SceneMessage& message){
    const auto& route=message.binding;
    const auto session=route.session,seq=message.sequence;
    auto it=controllers_.find(session);
    if(it==controllers_.end()||it->second.character!=route.character_id||
       controlling_player(session)!=route.player_id||seq<=it->second.sequence)return NAUTILUS_DENIED;
    auto apply=[&]<typename T>(const T& cmd)->int32_t{
        if constexpr(std::is_same_v<T,input::Move>||std::is_same_v<T,input::Cancel>){
            if(cmd.continuous&&(!cmd.serial||cmd.serial<=it->second.motion_ack))return NAUTILUS_STALE_REVISION;
            int32_t result;
            if constexpr(std::is_same_v<T,input::Move>)
                result=submit_player(session,seq,cmd.movement,cmd.facing,cmd.flags,cmd.action,cmd.target,cmd.continuous);
            else result=cancel_player_input(session,seq,cmd.continuous);
            if(result==NAUTILUS_OK&&cmd.continuous)it->second.motion_ack=cmd.serial;
            return result;
        }else if constexpr(std::is_same_v<T,input::Aim>){
            auto& reply=it->second.aim;
            if(cmd.serial<=std::max(reply.accepted,reply.rejected))return NAUTILUS_STALE_REVISION;
            const auto code=player_aim(session,seq,cmd.camera,cmd.direction);
            if(code==NAUTILUS_OK)reply.accepted=cmd.serial;
            else{reply.rejected=cmd.serial;reply.error=code;}
            return code;
        }
        else if constexpr(std::is_same_v<T,input::Switch>)return switch_player_item(session,seq,cmd.item);
        else if constexpr(std::is_same_v<T,input::RenameBag>){
            auto* actor=accept(session,seq);
            return actor?inventory_system_.rename_bag(actor->id,cmd.bag,cmd.name):NAUTILUS_DENIED;
        }else if constexpr(std::is_same_v<T,asset::Action>)return player_world_action(session,seq,cmd.action);
        else if constexpr(std::is_same_v<T,asset::Bind>)return player_bind_slot(session,seq,cmd.slot,cmd.item);
        else if constexpr(std::is_same_v<T,asset::Swap>)return player_swap_slots(session,seq,cmd.first,cmd.second);
        else if constexpr(std::is_same_v<T,asset::Equip>)return equip_player_item(session,seq,cmd.item,cmd.slot);
        else if constexpr(std::is_same_v<T,asset::Unequip>)return unequip_player_slot(session,seq,cmd.slot,cmd.bag,cmd.cell);
        else if constexpr(std::is_same_v<T,asset::Move>)return move_player_item(session,seq,cmd.item,cmd.bag,cmd.cell);
        else if constexpr(std::is_same_v<T,asset::Upgrade>)return player_upgrade(session,seq,cmd.building,cmd.revision);
        else if constexpr(std::is_same_v<T,asset::Access>)return player_set_access(session,seq,cmd.building,cmd.scope,cmd.revision);
        else if constexpr(std::is_same_v<T,asset::Grant>)return player_grant_access(session,seq,cmd.building,cmd.member,cmd.rights,cmd.revision);
        else if constexpr(std::is_same_v<T,asset::Facility>)return player_facility(session,seq,cmd.building,cmd.operation,cmd.item,cmd.count);
        else if constexpr(std::is_same_v<T,asset::Build>)return building_definition(cmd.kind)?int32_t(player_build(session,seq,cmd.kind,0,cmd.scope)):int32_t(NAUTILUS_INVALID_ARGUMENT);
        else if constexpr(std::is_same_v<T,asset::Craft>)return building_definition(cmd.kind)?int32_t(player_craft(session,seq,cmd.kind)):int32_t(NAUTILUS_INVALID_ARGUMENT);
        else if constexpr(std::is_same_v<T,asset::Remove>)return player_remove(session,seq,cmd.building);
    };
    return std::visit([&](const auto& body){return std::visit(apply,body);},message.body);
}
}
