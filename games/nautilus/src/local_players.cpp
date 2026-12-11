#include "nautilus/actor/actor_simulation.hpp"
#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <algorithm>
#include <stdexcept>

namespace nautilus {
uint64_t Game::join_player(uint64_t id){
    return join_member(id,nullptr);
}

uint64_t Game::join_member(uint64_t id,const PlayerData* saved,bool starter_kit){
    if(!id||(saved&&saved->player_id!=id))return 0;
    auto handle=domain_->create(saved,starter_kit);
    if(!handle)return 0;
    const auto placement=saved&&saved->current_planet_id==planet_id_?std::optional<ScenePose>{ScenePose{{saved->p,saved->f},saved->motion}}:std::nullopt;
    uint64_t session=0;
    try{session=attach_character(id,*handle,placement);}catch(...){domain_->destroy(*handle);throw;}
    if(!session)domain_->destroy(*handle);
    return session;
}
uint64_t Game::attach_character(uint64_t player,const CharacterHandle& handle,const std::optional<ScenePose>& placement){
    if(!player||!handle.actor||!handle.wallet||last_session_==UINT64_MAX||actors_.index_of(handle.actor))return 0;
    if(!characters_.get_snapshot(handle.actor))return 0;
    for(const auto& member:members_)if(actors_[member.index].player_id==player)return 0;
    world_system_.refresh_obstacles();
    const auto spawn=placement?std::optional<Pose>{placement->pose}:movement_system_.player_spawn();
    if(!spawn||!valid_pose(*spawn))return 0;
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physics_actor_capacity_&&actors_.size()+1>physics_actor_capacity_)enable_planet_physics();
#endif
    ActorRuntime actor;
    actor.id=handle.actor;actor.wallet_id=handle.wallet;actor.player_id=player;
    actor.collection_mask=handle.collection_mask;actor.quickslots=handle.quickslots;
    actor.pose=actor.nest=*spawn;
    actor.enable_weapon_control();actor.state.configure(group_rules_);
    if(placement){
        actor.height_=placement->motion.height_m;actor.vertical_speed_=placement->motion.vertical_speed_mps;
        actor.support_offset_m=placement->motion.support_offset_m;actor.control->air_jump_ready_=placement->motion.air_jump_ready;
    }
    const auto session=last_session_+1;
    const auto index=members_.size();
    members_.reserve(index+1);
    actor.session=session;
    session_members_.emplace(session,index);
    try{actors_.insert(std::move(actor),index);}
    catch(...){session_members_.erase(session);throw;}
    members_.push_back({index,0});
    last_session_=session;
    spatial_system_.rebuild_actors(actors_);
    return session;
}
CharacterHandle Game::character_handle(uint64_t session)const{
    const auto& actor=actors_[members_.at(session_members_.at(session)).index];
    return {actor.id,actor.wallet_id,actor.collection_mask,actor.quickslots};
}
ScenePose Game::character_pose(uint64_t session)const{
    const auto& actor=actors_[members_.at(session_members_.at(session)).index];
    return {actor.pose,{actor.height_,actor.vertical_speed_,actor.support_offset_m,actor.control->air_jump_ready_}};
}
PlayerData Game::capture_member(uint64_t session) const {
    const auto& actor=actors_[members_.at(session_members_.at(session)).index];
    PlayerData data;static_cast<CharacterData&>(data)=domain_->capture(character_handle(session));
    data.player_id=actor.player_id;data.current_planet_id=planet_id_;
    const auto placement=character_pose(session);
    data.p=placement.pose.p;data.f=placement.pose.f;data.motion=placement.motion;
    return data;
}
uint64_t Game::arrive_player(const PlayerData& saved){return join_member(saved.player_id,&saved);}
void Game::bind_local(uint64_t session){
    if(!session_members_.contains(session))throw std::invalid_argument("unknown local session");
    local_session_=session;
}
bool Game::restore_split(const PlayerData& player,const PlanetProgress& world){
    // 诊断候选实例：角色资产先独立校验，正式读档由宿主整体替换候选。
    if(tick_||player.current_planet_id!=planet_id_||!valid_pose({player.p,player.f})||
       !world_system_.validate_progress(world)||world.merchant_tool_stock>1)return false;
    auto candidate=domain_->create(&player);
    if(!candidate)return false;
    if(local_session_)leave_player(local_session_);
    if(!restore_planet(world)){domain_->destroy(*candidate);return false;}
    const auto session=attach_character(player.player_id,*candidate,ScenePose{{player.p,player.f},player.motion});
    if(!session){domain_->destroy(*candidate);return false;}
    bind_local(session);
    return true;
}
bool Game::detach_character(uint64_t session){
    const auto it=session_members_.find(session);
    if(it==session_members_.end())return false;
    const auto member_index=it->second;
    const auto member=members_[member_index];
    auto& actor=actors_[member.index];
    const auto actor_id=actor.id;
    action_system_.pause(actor);
    action_system_.clear_actor_actions(actor);
    combat_executor_.remove_arrows(actor.id);
    for(auto& other:actors_){
        if(other.id==actor_id)continue;
        const bool targeted=other.target_id==actor_id||
            (other.combat&&(other.combat->melee_target_.value_or(0)==actor_id||
             other.combat->attack_press_target_==actor_id||other.combat->projectile_target_==actor_id));
        if(targeted){action_system_.clear_actor_actions(other);other.target_id=0;other.ai_goal_valid=false;}
        if(other.pursuit.target==actor_id)other.pursuit={};
        if(other.ai_follow==actor_id||other.ai_observed_player==actor_id){other.ai_follow=other.ai_observed_player=0;other.ai_goal_valid=false;}
        if(other.control)std::erase_if(other.control->actions_,[&](const auto& command){
            return command.kind!=actor_switch_command&&command.locked_id==actor_id;
        });
        const auto* buffered=other.state.body().buffer.peek();
        if(buffered&&buffered->payload.locked_id==actor_id&&buffered->payload.kind!=actor_switch_command)
            other.state.body().buffer.clear();
    }
    session_members_.erase(it);
    // 解绑只移除场景运行壳，不改变角色域中的资产归属。
    if(local_session_==session)local_session_=0;
    actors_.erase(actor_id);
    members_.erase(members_.begin()+static_cast<std::ptrdiff_t>(member_index));
    for(auto& remaining:members_)if(remaining.index>member.index)--remaining.index;
    for(auto& [id,index]:session_members_)if(index>member_index)--index;
    online_slots_.clear();
    spatial_system_.rebuild_actors(actors_);
    return true;
}

bool Game::leave_player(uint64_t session){
    if(!session_members_.contains(session))return false;
    const auto handle=character_handle(session);
    if(!detach_character(session))return false;
    domain_->destroy(handle);
    return true;
}

// 同一会话共用递增序号。失败也消耗序号，重试需发新请求。
// 调用方只指定会话，不能指定执行者的角色 ID。
ActorRuntime* Game::accept(uint64_t session,uint64_t sequence){
    const auto it=session_members_.find(session);
    if(it==session_members_.end())return nullptr;
    auto& member=members_[it->second];
    if(sequence<=member.sequence)return nullptr;
    member.sequence=sequence;
    return &actors_[member.index];
}

nautilus_error Game::submit_player(uint64_t session,uint64_t sequence,Vec3 movement,Vec3 facing,
                                   uint32_t flags,uint32_t action,uint64_t target,bool update_continuous){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_DENIED;
    if(action>=actor_move_command||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    // 迟到的可靠动作不能覆盖已经到达的连续输入；两端使用同一入口。
    return ActorInputController::submit_motion(*actor,movement,facing,flags,action,target,update_continuous);
}

nautilus_error Game::cancel_player_input(uint64_t session,uint64_t sequence,bool update_continuous){
    auto* actor=accept(session,sequence);
    return actor?ActorInputController::submit_motion(*actor,{}, {},0,actor_cancel_ability_command,0,update_continuous):NAUTILUS_DENIED;
}

nautilus_error Game::player_aim(uint64_t session,uint64_t seq,Vec3 camera,Vec3 direction){
    auto* actor=accept(session,seq);
    if(!actor||!actor->combat)return NAUTILUS_DENIED;
    const double foot_radius=config_.radius+planet_.height(actor->pose.p)+actor->support_offset_m+actor->height_;
    return set_actor_aim(*actor,camera,direction,foot_radius)?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error Game::player_bind_slot(uint64_t session,uint64_t seq,uint32_t slot,uint64_t item){
    auto* actor=accept(session,seq);
    return actor?player_assets_.bind_quickslot_item(*actor,slot,item):NAUTILUS_DENIED;
}
nautilus_error Game::player_swap_slots(uint64_t session,uint64_t seq,uint32_t first,uint32_t second){
    auto* actor=accept(session,seq);
    if(!actor)return NAUTILUS_DENIED;
    if(first>=actor->quickslots.size()||second>=actor->quickslots.size())return NAUTILUS_INVALID_ARGUMENT;
    std::swap(actor->quickslots[first],actor->quickslots[second]);
    return NAUTILUS_OK;
}

nautilus_error Game::switch_player_item(uint64_t session,uint64_t sequence,uint64_t item){
    auto* actor=accept(session,sequence);
    return actor?action_system_.queue_switch(*actor,item):NAUTILUS_DENIED;
}

nautilus_error Game::equip_player_item(uint64_t session,uint64_t sequence,uint64_t item,int32_t slot){
    auto* actor=accept(session,sequence);
    return actor?player_assets_.equip_item(*actor,item,slot):NAUTILUS_DENIED;
}
nautilus_error Game::unequip_player_slot(uint64_t session,uint64_t sequence,uint32_t slot,int32_t bag,uint32_t cell){
    auto* actor=accept(session,sequence);
    return actor?player_assets_.unequip_slot(*actor,slot,bag,cell):NAUTILUS_DENIED;
}
nautilus_error Game::move_player_item(uint64_t session,uint64_t sequence,uint64_t item,uint32_t bag,uint32_t cell){
    auto* actor=accept(session,sequence);
    return actor?inventory_system_.move_item(actor->id,item,bag,cell):NAUTILUS_DENIED;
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

std::optional<Game::LocalMotion> Game::player_motion(uint64_t session)const{
    const auto it=session_members_.find(session);
    if(it==session_members_.end())return std::nullopt;
    const auto& actor=actors_[members_[it->second].index];
    const auto& input=*actor.control;
    LocalMotion out;
    out.id=actor.id;out.pose=actor.pose;
    out.foot=add(combat_executor_.ground_position(actor),scale(actor.pose.p,actor.height_));
    out.state=capture_motion_state(actor);
    out.movement=input.movement_.value_or(Vec3{});
    return out;
}

void Game::network_actors(std::vector<nautilus_actor>& rows,std::vector<std::pair<ActorId,ActorId>>& targets,
                          std::vector<nautilus_motion_collider>* colliders)const{
    if(colliders){colliders->clear();colliders->reserve(actors_.size());}
    rows.resize(actors_.size());
    read_actors(rows);
    size_t count=0;
    targets.clear();
    for(size_t i=0;i<actors_.size();++i){
        const auto& actor=actors_[i];
        if(!actor.present())continue;
        if(actor.target_id)targets.emplace_back(actor.id,actor.target_id);
        const auto execution=action_system_.execution(actor);
        if(execution.target&&execution.target!=actor.target_id)targets.emplace_back(actor.id,execution.target);
        if(colliders){
            const auto body=movement_system_.body_profile(actor.kind);
            const auto base=scale(actor.pose.p,actor_foot_radius(actor,config_.radius,planet_.height(actor.pose.p)));
            colliders->push_back({base,actor.pose.p,body.radius,body.height,actor.id,actor.kind,actor.mode,0});
        }
        rows[count++]=rows[i];
    }
    rows.resize(count);
}

std::optional<Game::LocalView> Game::player_view(uint64_t session,bool include_actors)const{
    const auto it=session_members_.find(session);
    if(it==session_members_.end())return std::nullopt;
    const auto& member=members_[it->second];
    const auto& actor=actors_[member.index];
    const auto gold=economy_system_.balance(actor.wallet_id);
    LocalView view{actor.id,tick_,inventory_system_.view(actor.id,gold),inventory_system_.bag_names_for(actor.id),
        player_assets_.attributes_for(actor),world_system_.friendship(),actor.quickslots,{},actor.pending_item,{}};
    for(size_t i=0;i<view.slots.size();++i)if(view.slots[i])view.slot_gears[i]=inventory_system_.item_gear_for(actor.id,view.slots[i]);
    view.movement_scale=actor.status.staggered()?0.:action_system_.movement_scale(actor,action_system_.aim_active(actor));
    view.surface_scale=motion_surface_scale(planet_.surface(actor.pose.p));
    if(actor.control)view.action_results=actor.control->results_;
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears{};
    for(uint32_t k=0;k<NAUTILUS_SLOT_COUNT;++k){
        worn_items[k]=inventory_system_.worn_item_for(actor.id,k);
        worn_gears[k]=inventory_system_.worn_for(actor.id,k);
    }
    std::vector<ActorItemFact> items;
    for(const auto& item:view.inventory.items){
        const auto index=inventory_system_.gear_index(item.definition_id);
        if(index>=0)items.push_back({item.id,static_cast<uint32_t>(index+1),
            static_cast<uint32_t>(inventory_system_.gear_slot(index))});
    }
    const auto facts=characters_.get_snapshot(actor.id);
    if(facts){
        const auto& v=facts.value;
        view.actor_simulation=encode_actor_simulation(actor,{v.alive,v.stamina,v.effective_attributes.max_stamina,
            v.effective_attributes.movement_speed_mps,v.faction},worn_items,worn_gears,items);
    }
    if(include_actors){
        std::vector<std::pair<ActorId,ActorId>> targets;
        network_actors(view.visible,targets);
    }
    return view;
}
}
