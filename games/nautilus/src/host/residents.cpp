#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include "gamekit/actor/controller.hpp"
#include <stdexcept>

namespace nautilus {
bool GameHost::practice_profession(const Binding& binding,gamekit::profession::Definition definition,
                                   int64_t amount,uint64_t serial){
    if(!current(binding)||instance_busy(binding.address.instance_id))return false;
    return services_->professions_.practice(directory_,binding.character_id,std::move(definition),amount,serial);
}
std::optional<gamekit::profession::Progress> GameHost::profession_progress(uint64_t character,uint64_t profession)const{
    return services_->professions_.progress(character,profession);
}

bool GameHost::grant_starter_items(uint64_t id){
    const auto at=residence(id);
    return at?runtime(at->instance_id).grant_starter_items(id):detached_.grant_starter_items(id);
}

bool GameHost::create_player(uint64_t id,std::string key){
    return (key.empty()||valid_character_key(key))&&directory_.add(PlayerRecord{id,std::move(key)});
}
bool GameHost::create_character(uint64_t id,const CharacterData* saved,bool starter){
    // 单独导入角色也必须检查其他活动域和休眠仓库。完整恢复使用统一去重表。
    if(saved){
        for(const auto& item:saved->equipped)if(scenes_.contains_item(item.item_id))return false;
        for(const auto& item:saved->stacks)if(scenes_.contains_item(item.item_id))return false;
    }
    return add_character(id,saved,starter);
}
bool GameHost::add_character(uint64_t id,const CharacterData* saved,bool starter,EntityId restored){
    if(!id||directory_.characters().contains(id))return false;
    // 导入模板创建新实体。只有完整读档能恢复原编号。
    if(restored&&!entities_->restore(restored,EntityKind::character,0))return false;
    const auto entity=restored?restored:entities_->create(EntityKind::character,0);
    auto rollback=[&]{directory_.remove_character(id);entities_->retire(entity,{EntityKind::character,0});};
    try{
        if(directory_.add(CharacterRecord{id,entity})&&detached_.create(id,entity,saved,starter))return true;
    }catch(...){rollback();throw;}
    rollback();return false;
}
bool GameHost::assign_character_owner(uint64_t player,uint64_t character){return directory_.assign_character_owner(character,player);}
bool GameHost::unassign_character_owner(uint64_t character){
    for(const auto& [player,binding]:online_)if(binding.character_id==character)return false;
    if(services_->production_.references(character)||services_->commerce_.references_carrier(character)||
       services_->payments_.references(character))return false;
    return directory_.unassign_character_owner(character);
}

bool GameHost::destroy_player(uint64_t id){
    if(services_->warfare_.references(id)||online_.contains(id)||organizations().references(id)||services_->social_.references(id)||services_->property_.references(id)||
       services_->construction_.references(id)||services_->dungeons_.references(id)||services_->world_events_.references(id)||services_->law_enforcement_.references(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.player==id)return false;
    // 持久资产关系仍引用该玩家时禁止删除身份。
    for(const auto& [instance_id,scene]:directory_.instances()){
        const auto data=scenes_.capture(instance_id);
        const auto* surface=std::get_if<SurfaceInstanceData>(&data);
        if(!surface||!surface->progress)continue;
        for(const auto& row:surface->progress->building_access)
            if(row.access.owner==id||row.access.grants.contains(id))return false;
        for(const auto& row:surface->progress->facilities)
            for(const auto& job:row.jobs)if(job.task.initiator==id)return false;
        for(const auto& job:surface->progress->production_history)if(job.task.initiator==id||job.recipient==id)return false;
    }
    if(!directory_.remove_player(id))return false;
    services_->offline_.forget_player(id);
    asset_receipt_index_.erase(id);return true;
}
bool GameHost::destroy_character(uint64_t id){
    if(!directory_.characters().contains(id)||residence(id)||directory_.character_owner(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.character==id)return false;
    if(services_->commerce_.references_carrier(id)||services_->production_.references(id)||services_->city_services_.references(id)||services_->vehicles_.aboard(id)||services_->exploration_.references_character(id)||
       services_->research_.references(id)||services_->quests_.references_character(id)||services_->payments_.references(id)||!detached_.destroy(id))return false;
    if(!entities_->retire(character_entity(id),{EntityKind::character,0}))throw std::logic_error("角色归属错误");
    services_->offline_.forget_character(id);
    services_->professions_.erase(id);
    locations_.erase(id);return directory_.remove_character(id);
}

std::optional<InstanceAddress> GameHost::residence(uint64_t id)const noexcept{
    const auto it=directory_.characters().find(id);
    if(it==directory_.characters().end())return {};
    const auto record=entity(it->second.entity_id);
    if(!record||!record->instance_id)return {};
    return InstanceAddress{directory_.mounts().at(record->instance_id).universe_id,record->instance_id};
}
CharacterData GameHost::capture_character(uint64_t id)const{
    const auto at=residence(id);
    return at?runtime(at->instance_id).capture_character(id):detached_.capture(id);
}
std::optional<CharacterLocation> GameHost::character_location(uint64_t id)const{
    if(const auto at=residence(id))return CharacterLocation{*at,runtime(at->instance_id).character_placement(id)};
    const auto it=locations_.find(id);return it==locations_.end()?std::nullopt:std::optional<CharacterLocation>{it->second};
}
bool GameHost::place_character(uint64_t character,InstanceAddress address,const std::optional<ScenePlacement>& pose,ControllerKind kind){
    if(!directory_.characters().contains(character)||residence(character)||
       !gamekit::actor::ControllerBinding{kind}.valid()||!directory_.valid_address(address))return false;
    if(const auto ship=services_->vehicles_.aboard(character);ship&&services_->ship(ship)->address!=address)return false;
    if(instance_busy(address.instance_id)||!activate_instance(address))return false;
    auto& target=runtime(address.instance_id);
    bool staged=false;
    try{
        staged=target.stage(character,detached_.capture(character),pose,kind);
        if(!staged){scenes_.sleep_if_idle(address.instance_id);return false;}
        if(!entities_->transfer(character_entity(character),{EntityKind::character,0},address.instance_id))
            throw std::logic_error("角色入场归属错误");
    }catch(...){
        if(staged)target.retire(character);
        scenes_.sleep_if_idle(address.instance_id);
        throw;
    }
    if(!detached_.destroy(character))throw std::logic_error("未驻留角色缺失");
    locations_.erase(character);
    return true;
}
bool GameHost::remove_character_from_scene(uint64_t character){
    const auto at=residence(character);if(!at||instance_busy(at->instance_id))return false;
    auto& active=runtime(at->instance_id);
    if(active.character_controller(character)==ControllerKind::player)return false;
    const auto data=active.capture_character(character);
    if(!detached_.create(character,data.entity_id,&data))return false;
    try{locations_.insert_or_assign(character,CharacterLocation{*at,active.character_placement(character)});}
    catch(...){detached_.destroy(character);throw;}
    if(!entities_->transfer(data.entity_id,{EntityKind::character,at->instance_id},0)){
        locations_.erase(character);detached_.destroy(character);return false;
    }
    active.retire(character);
    scenes_.sleep_if_idle(at->instance_id);
    return true;
}
}
