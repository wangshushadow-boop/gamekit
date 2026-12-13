#include "nautilus/scene_manager.hpp"

namespace nautilus {
std::optional<std::vector<InstanceBinding>> SceneManager::commit_transfer(const TransferPlan& plan){
    const auto from=plan.members.front().address.instance_id;
    const auto to=plan.destination.instance_id;
    if(busy(from)||busy(to)||!active(from)||!active(to))return {};
    auto& source=at(from);
    auto& target=at(to);
    auto moved=plan.members;
    size_t staged=0;
    auto commit=[&]{
        for(auto& binding:moved){
            const auto id=binding.character_id;
            const auto entity=plan.entities[staged];
            if(entities_->lookup(entity)!=EntityRecord{EntityKind::character,from}||
               source.character_controller(id)!=ControllerKind::player)return false;
            const auto data=source.capture_character(id);
            if(data.entity_id!=entity||!target.stage(id,data,{},ControllerKind::none))return false;
            ++staged;
            binding.address=plan.destination;
            binding.session=target.take_control(id,binding.player_id);
            if(!binding.session)return false;
            if(plan.local_player==binding.player_id)target.bind_local(binding.session);
        }
        return entities_->transfer_group(plan.entities,from,to);
    };

    // 批量转移实体归属是唯一提交点。此前任一成员失败，逆序撤销目标副本。
    bool committed=false;
    try{committed=commit();}
    catch(const std::exception&){}
    if(!committed){
        while(staged)target.retire(moved[--staged].character_id);
        return {};
    }
    for(const auto& binding:plan.members){
        source.retire(binding.character_id);
        source.discard(binding.session);
    }
    return moved;
}
}
