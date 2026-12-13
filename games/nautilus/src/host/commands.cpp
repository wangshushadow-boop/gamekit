#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <stdexcept>

namespace nautilus {
namespace {
AssetWriteScope write_scope(const asset::Request& request){
    if(std::holds_alternative<asset::Organization>(request))return AssetWriteScope::organizations;
    const auto& command=std::get<asset::Command>(request);
    if(std::holds_alternative<asset::Bind>(command)||std::holds_alternative<asset::Swap>(command)||
       std::holds_alternative<asset::Equip>(command)||std::holds_alternative<asset::Unequip>(command)||
       std::holds_alternative<asset::Move>(command)||std::holds_alternative<asset::Craft>(command))
        return AssetWriteScope::character;
    return AssetWriteScope::character_and_scene;
}
}
nautilus_error GameHost::organization_action(uint64_t player,uint32_t op,uint64_t target,uint32_t rights){
    if(!online_.contains(player))return NAUTILUS_DENIED;
    if((op==1||op==3||op==4)&&services_->warfare_.active_for(player))return NAUTILUS_DENIED;
    if(op==5&&!rights&&services_->warfare_.active_for(target))return NAUTILUS_DENIED;
    using gamekit::organization::Error;
    auto candidate=std::make_shared<OrganizationManager>(*organizations_);
    Error result=Error::invalid_argument;
    switch(op){
        // 当前游戏不开放解散和移交，沿用创始人的编号作为组织编号。
        case 1:result=candidate->create(player,player);break;
        case 2:
            if(!directory_.players().contains(target))return NAUTILUS_INVALID_ARGUMENT;
            if(!services_->social_.can_invite(player,target))return NAUTILUS_DENIED;
            result=candidate->invite(player,target);break;
        case 3:
            if(!services_->social_.can_invite(target,player))return NAUTILUS_DENIED;
            result=candidate->accept(player,target);break;
        case 4:result=candidate->leave(player);break;
        case 5:
            if(rights&~NAUTILUS_ASSET_ALL)return NAUTILUS_DENIED;
            result=rights?candidate->set_role(player,target,rights):candidate->remove_member(player,target);
            break;
        default:return NAUTILUS_INVALID_ARGUMENT;
    }
    if(result!=Error::none||!services_->social_.organization_changed())return NAUTILUS_DENIED;
    scenes_.publish_organizations(candidate);
    organizations_=std::move(candidate);
    return NAUTILUS_OK;
}
const GameHost::AssetTransaction* GameHost::asset_receipt(uint64_t player,uint64_t serial)const noexcept{
    const auto it=asset_receipt_index_.find(player);
    if(it==asset_receipt_index_.end()||it->second.empty())return nullptr;
    if(!serial)return &asset_transactions_.at(it->second.rbegin()->second);
    const auto row=it->second.find(serial);return row==it->second.end()?nullptr:&asset_transactions_.at(row->second);
}
bool GameHost::current(const Binding& binding)const noexcept{
    const auto it=online_.find(binding.player_id);
    return it!=online_.end()&&it->second==binding&&residence(binding.character_id)==binding.address;
}
bool GameHost::post_motion(const Binding& binding,uint64_t sequence,input::Command command){
    return current(binding)&&!instance_busy(binding.address.instance_id)&&runtime(binding.address.instance_id).post({binding,sequence,std::move(command)});
}
int32_t GameHost::dispatch_input(const Binding& binding,uint64_t sequence,input::Command command){
    simulation_transactions_.clear();
    if(!current(binding)||instance_busy(binding.address.instance_id))return NAUTILUS_DENIED;
    auto& scene=runtime(binding.address.instance_id);
    int32_t result=NAUTILUS_DENIED;
    auto changes=scene.observe([&]{result=scene.dispatch({binding,sequence,std::move(command)});});
    record_changes(binding.address,std::move(changes));
    return result;
}
int32_t GameHost::replay_asset(const Binding& binding,uint64_t serial,InstanceAddress address,std::string_view request)const{
    const auto* receipt=serial&&current(binding)?asset_receipt(binding.player_id,serial):nullptr;
    return receipt&&receipt->character==binding.character_id&&receipt->address==address&&receipt->request==request?receipt->result:NAUTILUS_STALE_REVISION;
}
int32_t GameHost::transact_asset(const Binding& binding,uint64_t sequence,uint64_t serial,std::string request,
    const asset::Request& command,bool& committed){
    return transact_request(binding,serial,std::move(request),write_scope(command),[&]() -> int32_t {
        if(const auto* org=std::get_if<asset::Organization>(&command))
            return organization_action(binding.player_id,org->operation,org->target,org->rights);
        const auto& scene_command=std::get<asset::Command>(command);
        const auto* grant=std::get_if<asset::Grant>(&scene_command);
        if(grant&&!directory_.players().contains(grant->member))return NAUTILUS_INVALID_ARGUMENT;
        const auto address=binding.address;
        const auto result=runtime(address.instance_id).dispatch({binding,sequence,scene_command});
        // 即时采集不会等待下一次固定步，先归档勘探事实再交回回执。
        if(std::holds_alternative<asset::Action>(scene_command))record_changes(address,{});
        return result;
    },committed);
}
int32_t GameHost::transact_world(const Binding& binding,uint64_t serial,std::string request,
    const std::function<bool()>& apply,bool& committed){
    // 跨场景提交需要完整检查点，先收回所有实例的写权限。
    if(!idle()){committed=false;return NAUTILUS_DENIED;}
    return transact_request(binding,serial,std::move(request),AssetWriteScope::character_and_scene,
        [&]{return apply()?NAUTILUS_OK:NAUTILUS_DENIED;},committed);
}
int32_t GameHost::transact_request(const Binding& binding,uint64_t serial,std::string request,AssetWriteScope scope,
    const std::function<int32_t()>& apply,bool& committed){
    committed=false;
    if(!current(binding)||instance_busy(binding.address.instance_id))return NAUTILUS_DENIED;
    const auto player=binding.player_id;
    const auto address=binding.address;
    if(!serial||serial>9007199254740991ULL||request.empty()||request.size()>200)return NAUTILUS_INVALID_ARGUMENT;
    const auto* previous=asset_receipt(player);
    const auto high=previous?previous->serial:0;
    if(serial<=high)return replay_asset(binding,serial,address,request);
    if(serial!=high+1)return NAUTILUS_STALE_REVISION;
    // 回调可能换场或追加模拟日志，先固定原绑定和事务编号。
    const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
    if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
    auto& index=asset_receipt_index_[player];
    auto [it,inserted]=asset_transactions_.emplace(id,AssetTransaction{id,player,binding.character_id,serial,tick_,address,scope,std::move(request),0});
    if(!inserted)throw std::logic_error("资产事务编号冲突");
    try{
        if(!index.emplace(serial,id).second)throw std::logic_error("资产序号冲突");
        it->second.result=apply();
    }
    catch(...){index.erase(serial);asset_transactions_.erase(it);throw;}
    committed=true;return it->second.result;
}

void GameHost::record_changes(InstanceAddress address,std::vector<AssetChange> entries){
    // 工作线程交回场景后再把已确认的采集按星球归档。
    if(runtime(address.instance_id).kind()==SceneKind::surface){
        const auto planet=directory_.mounts().at(address.instance_id).planet_id;
        services_->collect_encounters(address);
        for(const auto& row:surface_scene(address.instance_id).take_surveys()){
            if(services_->exploration_.find(row.character,planet,row.discovery))continue;
            const auto fact=services_->exploration_.survey(row.character,planet,row.discovery);
            if(!fact)throw std::logic_error("无效的采集发现记录");
            services_->quests_.apply_fact(*fact);
        }
    }
    for(auto& [character,scope,request]:entries){
        if(residence(character)!=address)throw std::logic_error("非驻留场景提交角色资产");
        const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
        if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
        asset_transactions_.emplace(id,AssetTransaction{id,directory_.character_owner(character),character,0,tick_,address,scope,std::move(request),NAUTILUS_OK});
        simulation_transactions_.push_back(id);
    }
}
}
