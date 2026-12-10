#include "nautilus/nautilus_game.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <algorithm>

namespace nautilus {
uint64_t Game::join_player(uint64_t id){
    return join_member(id,nullptr);
}

uint64_t Game::join_member(uint64_t id,const PlayerData* saved){
    if(!id || last_session_==UINT64_MAX)return 0;
    // 角色数组只追加，重生替换角色 ID，但成员下标与钱包保持稳定。
    for(size_t i=0;i<members_.size();++i){
        auto& member=members_[i];
        auto& actor=actors_[member.index];
        if(actor.player_id!=id)continue;
        if(actor.session)return 0;
        member.sequence=0;
        session_members_.emplace(last_session_+1,i);
        return actor.session=++last_session_;
    }
    world_system_.refresh_obstacles();
    auto spawn=saved&&saved->current_planet_id==planet_id_?std::optional<Pose>{{saved->p,saved->f}}:movement_system_.guest_spawn();
    if(!spawn)return 0;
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
    if(!inventory_system_.create_guest_bags(actor.id,bag_count) ||
       (!saved && (inventory_system_.give(actor.id,"nautilus_tool")!=gamekit::inventory::InventoryError::none ||
                   !player_assets_.grant_starter_items(actor.id) ||
                   !player_assets_.equip_starter_main_hand(actor.id)))){
        inventory_system_.release_npc(actor.id);
        characters_.destroy(actor.id);
        return 0;
    }
    if(saved){
        std::unordered_map<uint64_t,uint64_t> ids;
        uint32_t equipped=0;
        if(!inventory_system_.restore_bags(actor.id,*saved,equipped,&ids))throw std::runtime_error("访客背包恢复失败");
        for(size_t i=0;i<saved->quickslots.size();++i)if(auto old=saved->quickslots[i]){
            if(!ids.contains(old)||std::find(actor.quickslots.begin(),actor.quickslots.end(),ids.at(old))!=actor.quickslots.end()||
               player_assets_.bind_quickslot_item(actor,static_cast<uint32_t>(i),ids.at(old))!=NAUTILUS_OK)
                throw std::runtime_error("访客快捷槽无效");
        }
        if(saved->current_planet_id==planet_id_){
            actor.height_=saved->motion.height_m;actor.vertical_speed_=saved->motion.vertical_speed_mps;
            actor.support_offset_m=saved->motion.support_offset_m;actor.control->air_jump_ready_=saved->motion.air_jump_ready;
        }
        const auto stats=player_assets_.attributes_for(actor);
        if(saved->hp>stats.max_health||!characters_.apply_health_delta(actor.id,static_cast<float>(saved->hp-stats.health))||
           (saved->stamina&&(*saved->stamina>stats.max_stamina||!characters_.apply_stamina_delta(actor.id,static_cast<float>(*saved->stamina-stats.stamina)))))
            throw std::runtime_error("访客属性恢复失败");
    }
    const auto wallet=economy_system_.create_guest_wallet(saved?saved->gold:config_.player_gold);
    actor.session=++last_session_;
    actors_.append(std::move(actor));
    members_.push_back({actors_.size()-1,wallet,0});
    session_members_.emplace(last_session_,members_.size()-1);
    step_speeds_.push_back(0);
    world_system_.rebuild_spatial();
    return last_session_;
}

std::vector<PlayerData> Game::capture_guests()const{
    std::vector<PlayerData> result;
    for(const auto& member:members_){
        if(!member.index)continue;
        const auto& actor=actors_[member.index];
        const auto stats=player_assets_.attributes_for(actor);
        const auto gold=economy_system_.balance(member.wallet);
        PlayerData data{actor.player_id,0,planet_id_,gold,actor.pose.p,actor.pose.f,stats.health,0};
        data.bag_names=inventory_system_.bag_names_for(actor.id);
        data.motion={actor.height_,actor.vertical_speed_,actor.support_offset_m,actor.control->air_jump_ready_};
        data.stamina=stats.stamina;
        data.quickslots=actor.quickslots;
        for(const auto& item:inventory_system_.view(actor.id,gold).items){
            if(item.slot<0)data.stacks.push_back({item.definition_id,item.quantity,static_cast<uint32_t>(item.bag_index),item.slot_index,item.id});
            else data.equipped.push_back({item.definition_id,static_cast<uint32_t>(item.slot),item.id});
        }
        result.push_back(std::move(data));
    }
    return result;
}
bool Game::restore_guest(const PlayerData& data){
    const auto session=join_member(data.player_id,&data);
    return session&&leave_player(session);
}

bool Game::leave_player(uint64_t session){
    const auto it=session_members_.find(session);
    if(it==session_members_.end())return false;
    auto& actor=actors_[members_[it->second].index];
    action_system_.pause(actor);
    action_system_.clear_actor_actions(actor);
    combat_executor_.remove_arrows(actor.id);
    actor.session=0;
    for(auto& other:actors_){
        if(other.target_id==actor.id){other.target_id=0;other.ai_goal_valid=false;}
        if(other.ai_follow==actor.id){other.ai_follow=0;other.ai_goal_valid=false;}
    }
    session_members_.erase(it);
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
    if(actor->player_id!=player_id_ && (action==NAUTILUS_EQUIP_TOOL || action==NAUTILUS_EQUIP_BASIC_TOOL))return NAUTILUS_DENIED;
    // 可靠动作可能晚于更新的 UDP 移动；保留最新连续输入，仅排队该动作。
    if(!update_continuous){
        if(!action)return NAUTILUS_DENIED;
        auto& input=*actor->control;
        const auto saved=input.movement_;
        const auto rc=ActorInputController::submit(*actor,input.walk_,input.steer_,input.flags_,action,target);
        input.movement_=saved;
        if(rc==NAUTILUS_OK&&(action==NAUTILUS_DODGE_FORWARD||action==NAUTILUS_STEP_EVADE))
            input.actions_.back().dodge_direction=movement;
        return rc;
    }
    const auto rc=ActorInputController::submit(*actor,dot(movement,movement)>0,0,flags,action,target);
    if(rc==NAUTILUS_OK)ActorInputController::set_motion(*actor,movement,facing,action);
    return rc;
}

nautilus_error Game::cancel_player_input(uint64_t session,uint64_t sequence){
    auto* actor=accept(session,sequence);
    return actor?ActorInputController::submit(*actor,0,0,0,actor_cancel_ability_command,0):NAUTILUS_DENIED;
}

nautilus_error Game::player_aim(uint64_t session,uint64_t seq,Vec3 camera,Vec3 direction){
    auto* actor=accept(session,seq);
    if(!actor||!actor->combat)return NAUTILUS_DENIED;
    const auto offset=sub(camera,scale(actor->pose.p,config_.radius+planet_.height(actor->pose.p)+actor->support_offset_m+actor->height_));
    if(!std::isfinite(dot(offset,offset))||dot(offset,offset)>70.*70.||!valid_unit(direction))return NAUTILUS_INVALID_ARGUMENT;
    actor->combat->aim_ray_=AimRay{camera,direction};
    return NAUTILUS_OK;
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
    return actor && action_system_.request_switch(*actor,item)?NAUTILUS_OK:NAUTILUS_DENIED;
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
    out.state={actor.pose.p,actor.pose.f,actor.height_,actor.vertical_speed_,actor.support_offset_m,
               uint32_t(input.air_jump_ready_),uint32_t(input.air_jump_press_),input.jump_charge_s_};
    const auto& timeline=actor.state.body().timeline;
    if(action_system_.dodge_elapsed(actor)>=0&&!timeline.complete()){
        out.state.dodge_command=timeline.id();out.state.dodge_elapsed_s=timeline.elapsed();
        out.state.dodge_duration_s=action_system_.dodge_duration(actor);out.state.dodge_distance_m=input.dodge_distance_m_;
        out.state.dodge_direction=input.dodge_direction_;out.state.dodge_serial=timeline.serial();
        if(timeline.id()==NAUTILUS_DODGE_FORWARD)out.dodge_curve=input.dodge_curve_;
    }
    out.movement=input.movement_.value_or(Vec3{});out.facing=input.facing_;
    out.stance=actor.stance_;out.aiming=action_system_.aim_active(actor);
    out.movement_scale=action_system_.movement_scale(actor,out.aiming);
    out.blocked=actor.status.staggered()||actor.mode==NAUTILUS_REST;
    out.charge_allowed=action_system_.jump_charge_allowed(actor);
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
            const auto base=scale(actor.pose.p,config_.radius+planet_.height(actor.pose.p)+actor.height_+actor.support_offset_m);
            colliders->push_back({base,actor.pose.p,body.radius,body.height});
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
    const auto gold=member.wallet?economy_system_.balance(member.wallet):economy_system_.player_gold();
    LocalView view{actor.id,tick_,inventory_system_.view(actor.id,gold),inventory_system_.bag_names_for(actor.id),
        player_assets_.attributes_for(actor),world_system_.friendship(),actor.quickslots,{},actor.pending_item,{}};
    for(size_t i=0;i<view.slots.size();++i)if(view.slots[i])view.slot_gears[i]=inventory_system_.item_gear_for(actor.id,view.slots[i]);
    view.movement_scale=actor.status.staggered()?0.:action_system_.movement_scale(actor,action_system_.aim_active(actor));
    view.surface_scale=motion_surface_scale(planet_.surface(actor.pose.p));
    view.motion=*player_motion(session);
    std::array<uint64_t,NAUTILUS_SLOT_COUNT> worn_items{};
    std::array<uint32_t,NAUTILUS_SLOT_COUNT> worn_gears{};
    for(uint32_t k=0;k<NAUTILUS_SLOT_COUNT;++k){
        worn_items[k]=inventory_system_.worn_item_for(actor.id,k);
        worn_gears[k]=inventory_system_.worn_for(actor.id,k);
    }
    std::vector<ActorItemFact> items;
    for(const auto& item:view.inventory.items){
        const auto gear=inventory_system_.item_gear_for(actor.id,item.id);
        if(gear)items.push_back({item.id,gear,static_cast<uint32_t>(inventory_system_.gear_slot(gear-1))});
    }
    const auto facts=characters_.get_snapshot(actor.id);
    if(facts){
        const auto& v=facts.value;
        view.actor_simulation=encode_actor_simulation(actor,{v.alive,v.stamina,v.effective_attributes.max_stamina,
            v.effective_attributes.movement_speed_mps,v.faction},worn_items,worn_gears,items);
    }
    view.action_preview=action_system_.player_preview(actor);
    for(auto& entry:view.action_preview.commands)if(!entry.clip.empty())entry.contact=combat_executor_.geometry().contact_phase(entry.clip);
    for(const auto& item:view.inventory.items){
        if(item.slot>=0||(item.target_slot!=NAUTILUS_SLOT_MAIN_HAND&&item.target_slot!=NAUTILUS_SLOT_OFF_HAND))continue;
        const auto gear=inventory_system_.item_gear_for(actor.id,item.id);
        if(gear)view.switch_clips.emplace(item.id,weapon_system_.profile(gear).switch_animation);
    }
    if(include_actors){
        std::vector<std::pair<ActorId,ActorId>> targets;
        network_actors(view.visible,targets);
    }
    return view;
}
}
