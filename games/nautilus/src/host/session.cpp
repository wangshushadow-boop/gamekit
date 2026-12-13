#include "nautilus/game_host.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include "nautilus/business/simulation/scene_travel.hpp"
#include "nautilus/business/simulation/characters.hpp"
#include <stdexcept>

namespace nautilus {
bool GameHost::select_local_view(uint64_t player){
    const auto it=online_.find(player);
    if(it==online_.end()||instance_busy(it->second.address.instance_id))return false;
    auto& selected=runtime(it->second.address.instance_id);
    if(selected.kind()!=SceneKind::surface)return false; // 当前本地客户端只实现地表表现
    if(local_&&local_->player_id!=player){
        if(instance_busy(local_->address.instance_id))return false;
        runtime(local_->address.instance_id).bind_local(0);
    }
    selected.bind_local(it->second.session);local_=it->second;return true;
}

bool GameHost::set_character_controller(uint64_t character,ControllerKind kind){
    const auto at=residence(character);
    return at&&!instance_busy(at->instance_id)&&runtime(at->instance_id).set_controller(character,kind);
}
std::optional<GameHost::Binding> GameHost::control_character(uint64_t player,uint64_t character){
    const auto at=residence(character);
    return at?attach_player(player,character,*at):std::nullopt;
}
bool GameHost::release_player_control(uint64_t player,ControllerKind next){
    const auto it=online_.find(player);
    if(it==online_.end()||instance_busy(it->second.address.instance_id))return false;
    const auto binding=it->second;
    auto& scene=runtime(binding.address.instance_id);
    if(!scene.release_control(binding.session,next))return false;
    scene.discard(binding.session);
    online_.erase(it);
    if(local_&&local_->player_id==player)local_.reset();
    return true;
}
std::optional<GameHost::Binding> GameHost::attach_player(uint64_t player,uint64_t character,InstanceAddress address){
    if(!rules_.can_control(directory_,player,character)||generation_==UINT64_MAX||
       !directory_.valid_address(address)||instance_busy(address.instance_id))return {};
    const auto at=residence(character);
    if(at&&*at!=address)return {};
    if(!business::simulation::scene_travel::has_capacity(online_,address,rules_.config().line_capacity))return {};
    const auto view=business::simulation::characters::control_view(directory_,rules_.config().control_access,
        player,character,capture_character(character),0.);
    if(!view||!view->eligible)return {};
    // 先预留玩家的唯一控制名额。驻留与场景控制均成功后才签发新代次。
    auto [entry,inserted]=online_.try_emplace(player);
    if(!inserted)return {};
    std::optional<CharacterLocation> previous;
    bool placed=false;
    auto rollback=[&]{
        online_.erase(entry);
        if(!placed)return;
        if(!remove_character_from_scene(character))throw std::logic_error("角色入场回滚失败");
        if(previous)locations_.at(character)=*previous;
        else locations_.erase(character);
    };
    try{
        if(!at){
            previous=character_location(character);
            std::optional<ScenePlacement> pose;
            if(previous&&previous->address==address)pose=previous->placement;
            placed=place_character(character,address,pose);
        }
        if(at||placed){
            auto& scene=runtime(address.instance_id);
            const auto controller=scene.character_controller(character);
            if(const auto session=scene.take_control(character,player)){
                // 交接失败不得签发绑定，恢复接管前的控制方式。
                try{
                    if(!services_->catch_up(character))throw std::logic_error("离线交接失败");
                }catch(...){
                    scene.release_control(session,controller);
                    scene.discard(session);
                    throw;
                }
                entry->second={address,session,player,character,++generation_};
                return entry->second;
            }
        }
    }catch(...){rollback();throw;}
    rollback();
    return {};
}

bool GameHost::disconnect_player(const Binding& binding){
    // 迟到的断连不能释放同一玩家重连或换角后的新会话。
    if(!current(binding)||instance_busy(binding.address.instance_id))return false;
    const auto policy=rules_.config().on_disconnect;
    const auto next=policy==DisconnectPolicy::ai?ControllerKind::ai:ControllerKind::none;
    if(!services_->offline_.disconnect(binding.character_id,tick_*simulation_step_ms))return false;
    if(!release_player_control(binding.player_id,next))throw std::logic_error("场景控制关系与在线绑定不一致");
    if(policy==DisconnectPolicy::despawn&&!remove_character_from_scene(binding.character_id))
        throw std::logic_error("离线角色未能退出场景");
    return true;
}
}
