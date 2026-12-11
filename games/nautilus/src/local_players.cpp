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
    if(!id||last_session_==UINT64_MAX||(saved&&saved->player_id!=id))return 0;
    for(const auto& member:members_)if(actors_[member.index].player_id==id)return 0;
    world_system_.refresh_obstacles();
    auto spawn=saved&&saved->current_planet_id==planet_id_?std::optional<Pose>{{saved->p,saved->f}}:movement_system_.player_spawn();
    if(!spawn||!valid_pose(*spawn))return 0;
#ifdef NAUTILUS_PLANET_PHYSICS
    // Jolt 的刚体池创建后大小固定，角色增长时按倍数重建静态碰撞场景。
    if(physics_actor_capacity_ && actors_.size()+1>physics_actor_capacity_)enable_planet_physics();
#endif
    ActorRuntime actor;
    actor.pose=actor.nest=*spawn;
    actor.player_id=id;
    actor.enable_weapon_control();
    actor.state.configure(group_rules_);
    const auto created=characters_.create("nautilus_player");
    if(!created)return 0;
    actor.id=created.value;
    // 首次加入发放基础物资。重连不重复发放。
    const auto bag_count=saved?saved->bag_names.size():config_.bag_count;
    if(!inventory_system_.create_actor_bags(actor.id,bag_count) ||
       (!saved && (inventory_system_.give(actor.id,"nautilus_tool")!=gamekit::inventory::InventoryError::none ||
                   (starter_kit&&(!player_assets_.grant_starter_items(actor.id) ||
                   !player_assets_.equip_starter_main_hand(actor.id)))))){
        inventory_system_.release_actor(actor.id);
        characters_.destroy(actor.id);
        return 0;
    }
    if(saved&&!restore_member(actor,*saved)){
        inventory_system_.release_actor(actor.id);
        characters_.destroy(actor.id);
        return 0;
    }
    actor.wallet_id=economy_system_.create_wallet(saved?saved->gold:config_.player_gold);
    actor.session=++last_session_;
    // 玩家区紧凑存放；没有固定主角色下标，NPC 索引在结构变动后重建。
    const auto index=members_.size();
    actors_.insert(std::move(actor),index);
    members_.push_back({index,0});
    session_members_.emplace(last_session_,members_.size()-1);
    world_system_.rebuild_spatial();
    return last_session_;
}

PlayerData Game::capture_member(uint64_t session) const {
    return capture_member_data(members_.at(session_members_.at(session)));
}

PlayerData Game::capture_member_data(const Member& member) const {
    const auto& actor=actors_[member.index];
    const auto stats=player_assets_.attributes_for(actor);
    const auto gold=economy_system_.balance(actor.wallet_id);
    PlayerData data{actor.player_id,0,planet_id_,gold,actor.pose.p,actor.pose.f,stats.health,actor.collection_mask};
    data.motion={actor.height_,actor.vertical_speed_,actor.support_offset_m,actor.control->air_jump_ready_};
    data.stamina=stats.stamina;
    data.quickslots=actor.quickslots;
    inventory_system_.capture(actor.id,data);
    return data;
}

bool Game::restore_member(ActorRuntime& actor,const PlayerData& saved){
    if(saved.collection_mask>127)return false;
    if(!player_assets_.restore_bags(actor,saved))return false;
    const auto stats=player_assets_.attributes_for(actor);
    if(saved.hp<=0||saved.hp>stats.max_health||!characters_.apply_health_delta(actor.id,float(saved.hp-stats.health)))return false;
    if(saved.stamina&&(*saved.stamina>stats.max_stamina||
       !characters_.apply_stamina_delta(actor.id,float(*saved.stamina-stats.stamina))))return false;
    const auto motion=saved.current_planet_id==planet_id_?saved.motion:SavedPlayerMotion{};
    actor.height_=motion.height_m;
    actor.vertical_speed_=motion.vertical_speed_mps;
    actor.support_offset_m=motion.support_offset_m;
    actor.control->air_jump_ready_=motion.air_jump_ready;
    actor.collection_mask=saved.collection_mask;
    return true;
}

uint64_t Game::arrive_player(const PlayerData& saved){
    return join_member(saved.player_id,&saved);
}
void Game::bind_local(uint64_t session){
    if(!session_members_.contains(session))throw std::invalid_argument("unknown local session");
    // 本地 C ABI 只绑定自己的角色；服务端不绑定任何本地角色。
    local_session_=session;
}
bool Game::restore_split(const PlayerData& player,const PlanetProgress& world){
    if(tick_||player.current_planet_id!=planet_id_)return false;
    if(local_session_)leave_player(local_session_);
    if(!restore_planet(world))return false;
    const auto session=arrive_player(player);
    if(!session)return false;
    bind_local(session);
    return true;
}
bool Game::leave_player(uint64_t session){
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
        if(other.target_id==actor.id){other.target_id=0;other.ai_goal_valid=false;}
        if(other.ai_follow==actor.id){other.ai_follow=0;other.ai_goal_valid=false;}
    }
    session_members_.erase(it);
    // 所有玩家经过完全相同的释放路径，宇宙层在调用前已捕获持久数据。
    if(local_session_==session)local_session_=0;
    inventory_system_.release_actor(actor_id);
    economy_system_.release_wallet(actor.wallet_id);
    if(characters_.destroy(actor_id)!=gamekit::character::CharacterError::none)
        throw std::logic_error("release actor failed");
    actors_.erase(actor_id);
    members_.erase(members_.begin()+static_cast<std::ptrdiff_t>(member_index));
    for(auto& remaining:members_)if(remaining.index>member.index)--remaining.index;
    for(auto& [id,index]:session_members_)if(index>member_index)--index;
    online_slots_.clear();
    world_system_.rebuild_spatial();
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
