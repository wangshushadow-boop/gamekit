#include "nautilus/scene_manager.hpp"

namespace nautilus {
std::optional<SceneManager::TransferPlan> SceneManager::plan_transfer(
    const InstanceBinding& binding,InstanceAddress to,bool local)const{
    const auto from=binding.address;
    // 只查询交接所需的身份与权限，计划本身不唤醒目标或复制资产。
    if(busy(from.instance_id)||busy(to.instance_id)||from==to)return {};
    if(!active(from.instance_id)||!directory_.valid_address(from)||!rules_.can_travel(directory_,from,to))return {};
    if(local&&directory_.kind(to.instance_id)!=SceneKind::surface)return {};
    const auto character=directory_.characters().find(binding.character_id);
    if(character==directory_.characters().end())return {};
    const auto entity=character->second.entity_id;
    if(entities_->lookup(entity)!=EntityRecord{EntityKind::character,from.instance_id}||
       at(from.instance_id).character_controller(binding.character_id)!=ControllerKind::player)return {};
    return TransferPlan{binding,to,entity,local};
}

std::optional<uint64_t> SceneManager::commit_transfer(const TransferPlan& plan){
    const auto& [binding,to,entity,local]=plan;
    const auto reviewed=plan_transfer(binding,to,local);
    if(!reviewed||reviewed->entity!=entity||!active(to.instance_id))return {};
    const auto from=binding.address;
    const auto id=binding.character_id;
    auto& source=at(from.instance_id);
    auto& target=at(to.instance_id);
    bool staged=false;
    auto commit=[&]()->std::optional<uint64_t>{
        const auto data=source.capture_character(id);
        if(data.entity_id!=entity)return {};
        staged=target.stage(id,data,{},ControllerKind::none);
        if(!staged)return {};
        const auto session=target.take_control(id,binding.player_id);
        if(!session)return {};
        if(local)target.bind_local(session);
        if(!entities_->transfer(entity,{EntityKind::character,from.instance_id},to.instance_id))return {};
        return session;
    };
    // 实体归属是提交点。此前的失败只撤销目标副本，源会话及收件箱保持原样。
    std::optional<uint64_t> session;
    try{session=commit();}
    catch(const std::exception&){session.reset();}
    if(!session){
        if(staged)target.retire(id);
        return {};
    }
    source.retire(id);
    source.discard(binding.session);
    return session;
}
}
