#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <algorithm>

namespace nautilus {
uint64_t Game::join_player(uint64_t id){
    if(!id || last_session_==UINT64_MAX)return 0;
    // 角色数组只追加，重生替换角色 ID，但成员下标与钱包保持稳定。
    for(auto& member:members_){
        auto& actor=actors_[member.index];
        if(actor.player_id!=id)continue;
        if(actor.session)return 0;
        member.sequence=0;
        return actor.session=++last_session_;
    }
    if(members_.size()>=max_players)return 0;
    members_.reserve(max_players);
    step_speeds_.reserve(actors_.size()+1);
    ActorRuntime actor;
    actor.player_id=id;
    actor.enable_weapon_control();
    actor.state.configure(group_rules_);
    const auto created=characters_.create("nautilus_player");
    if(!created)return 0;
    actor.id=created.value;
    // 首次加入发放基础物资。重连不重复发放。
    const auto starter=inventory_system_.gear_index(config_.starter_main_hand);
    if(!inventory_system_.create_guest_bag(actor.id) ||
       (starter>=0 && !inventory_system_.equip_npc(actor.id,starter+1)) ||
       (config_.starter_main_hand!="nautilus_tool" &&
        inventory_system_.give(actor.id,"nautilus_tool")!=gamekit::inventory::InventoryError::none)){
        inventory_system_.release_npc(actor.id);
        characters_.destroy(actor.id);
        return 0;
    }
    const auto wallet=economy_system_.create_guest_wallet(config_.player_gold);
    actor.session=++last_session_;
    actors_.append(std::move(actor));
    members_.push_back({actors_.size()-1,wallet,0});
    step_speeds_.push_back(0);
    world_system_.rebuild_spatial();
    return last_session_;
}

bool Game::leave_player(uint64_t session){
    if(!session)return false;
    for(const auto& member:members_){
        auto& actor=actors_[member.index];
        if(actor.session!=session)continue;
        action_system_.pause(actor);
        action_system_.clear_actor_actions(actor);
        combat_executor_.remove_arrows(actor.id);
        actor.session=0;
        for(auto& other:actors_){
            if(other.target_id==actor.id){other.target_id=0;other.ai_goal_valid=false;}
            if(other.ai_follow==actor.id){other.ai_follow=0;other.ai_goal_valid=false;}
        }
        return true;
    }
    return false;
}

// 同一会话共用递增序号。失败也消耗序号，重试需发新请求。
// 调用方只指定会话，不能指定执行者的角色 ID。
ActorRuntime* Game::accept(uint64_t session,uint64_t sequence){
    if(!session)return nullptr;
    for(auto& member:members_){
        auto& actor=actors_[member.index];
        if(actor.session==session && sequence>member.sequence){
            member.sequence=sequence;
            return &actor;
        }
    }
    return nullptr;
}

nautilus_error Game::submit_player(uint64_t session,uint64_t sequence,int32_t walk,int32_t steer,
                                   uint32_t flags,uint32_t action,uint64_t target){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_DENIED;
    if(action>=actor_move_command)return NAUTILUS_INVALID_ARGUMENT;
    if(actor->player_id!=player_id_ && (action==NAUTILUS_EQUIP_TOOL || action==NAUTILUS_EQUIP_BASIC_TOOL ||
       (action>=NAUTILUS_QUICKSLOT_1 && action<=NAUTILUS_QUICKSLOT_4)))return NAUTILUS_DENIED;
    return ActorInputController::submit(*actor,walk,steer,flags,action,target);
}

nautilus_error Game::switch_player_item(uint64_t session,uint64_t sequence,uint64_t item){
    auto* actor=accept(session,sequence);
    return actor && action_system_.request_switch(*actor,item)?NAUTILUS_OK:NAUTILUS_DENIED;
}

nautilus_error Game::player_facility(uint64_t session,uint64_t sequence,uint64_t building,
                                    uint32_t op,uint64_t item,uint32_t count){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_DENIED;
    return world_system_.facility_action(*actor,building,op,item,count);
}

uint32_t Game::player_build(uint64_t session,uint64_t sequence,uint32_t kind,double angle){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    return world_system_.place_building(*actor,kind,angle);
}
uint32_t Game::player_craft(uint64_t session,uint64_t sequence,uint32_t kind){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    return world_system_.craft(*actor,kind);
}
uint32_t Game::player_remove(uint64_t session,uint64_t sequence,uint64_t building){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    if(!building)return NAUTILUS_NO_BUILDING;
    return world_system_.remove_building(*actor,building);
}

std::optional<Game::LocalView> Game::player_view(uint64_t session)const{
    if(!session)return std::nullopt;
    for(const auto& member:members_){
        const auto& actor=actors_[member.index];
        if(actor.session!=session)continue;
        const auto gold=member.wallet?economy_system_.balance(member.wallet):economy_system_.player_gold();
        LocalView view{actor.id,tick_,inventory_system_.view(actor.id,gold),{}};
        view.visible.resize(actors_.size());
        read_actors(view.visible);
        std::erase_if(view.visible,[&](const auto& row){return !actors_[*actors_.index_of(row.id)].present();});
        return view;
    }
    return std::nullopt;
}
}
