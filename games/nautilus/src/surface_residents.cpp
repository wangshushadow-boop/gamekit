#include "nautilus/surface/actor_snapshot.hpp"
#include "nautilus/surface/spatial_rules.hpp"
#include "nautilus/actor/actor_simulation.hpp"
#include "nautilus/surface_scene.hpp"
#include "nautilus/controllers/player_controller.hpp"
#include <algorithm>
#include <stdexcept>

namespace nautilus {
ActorRuntime* SurfaceScene::resident_actor(uint64_t id)noexcept{
    const auto* character=domain_.find(id);if(!character)return nullptr;
    const auto i=actors_.index_of(character->actor);
    return i&&actors_[*i].character==character?&actors_[*i]:nullptr;
}
const ActorRuntime* SurfaceScene::resident_actor(uint64_t id)const noexcept{
    const auto* character=domain_.find(id);if(!character)return nullptr;
    const auto i=actors_.index_of(character->actor);
    return i&&actors_[*i].character==character?&actors_[*i]:nullptr;
}
bool SurfaceScene::has_residents()const noexcept{
    return std::any_of(actors_.begin(),actors_.end(),[](const auto& actor){return actor.character!=nullptr;});
}
bool SurfaceScene::insert_resident(CharacterState& character,const std::optional<SurfacePose>& placement,ControllerKind kind){
    if(kind>ControllerKind::ai||actors_.index_of(character.actor))return false;
    if(!characters_.get_snapshot(character.actor))return false;
    world_system_.refresh_obstacles();
    const auto spawn=placement?std::optional<Pose>{placement->pose}:movement_system_.player_spawn();
    if(!spawn||!valid_pose(*spawn))return false;
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physics_actor_capacity_&&actors_.size()+1>physics_actor_capacity_)enable_planet_physics();
#endif
    ActorRuntime actor;actor.id=character.actor;actor.character=&character;
    actor.controller={kind,0,0};actor.pose=actor.nest=*spawn;
    actor.ensure_input();actor.ensure_ability();actor.state.configure(group_rules_);sync_surface_motion(actor);
    if(placement){
        surface_height(actor)=placement->motion.height_m;surface_vertical_speed(actor)=placement->motion.vertical_speed_mps;
        surface_support_offset(actor)=placement->motion.support_offset_m;actor.jump_motion.air_jump_ready_=placement->motion.air_jump_ready;sync_surface_motion(actor);
    }
    // 已驻留角色按创建顺序排列，临时 NPC 不参与持久身份索引。
    const auto boundary=std::find_if(actors_.begin(),actors_.end(),[](const auto& row){return !row.character;});
    actors_.insert(std::move(actor),static_cast<size_t>(boundary-actors_.begin()));
    spatial_system_.sync_actors(actors_);
    return true;
}
bool SurfaceScene::mount_character(uint64_t id,const std::optional<ScenePlacement>& placement,ControllerKind kind){
    auto* character=domain_.find(id);
    if(!character)return false;
    std::optional<SurfacePose> surface;
    if(placement){
        const auto* pose=std::get_if<SurfacePose>(&*placement);
        if(!pose||!valid_surface_placement(*pose))return false;
        surface=*pose;
    }
    return insert_resident(*character,surface,kind);
}
uint64_t SurfaceScene::take_control(uint64_t id,uint64_t player){
    auto* actor=resident_actor(id);
    if(!actor||last_session_==UINT64_MAX)return 0;
    auto binding=actor->controller;
    if(!binding.acquire(player,last_session_+1))return 0;
    for(const auto& row:actors_)if(row.player_controlled()&&row.controller.player_id==player)return 0;
    const auto session=last_session_+1;
    if(!controllers_.emplace(session,ControlSession{id,0}).second)return 0;
    action_system_.pause(*actor);action_system_.clear_actor_actions(*actor);
    actor->controller=binding;
    last_session_=session;return session;
}
bool SurfaceScene::release_control(uint64_t session,ControllerKind next){
    const auto it=controllers_.find(session);
    if(it==controllers_.end())return false;
    auto* actor=resident_actor(it->second.character);if(!actor)return false;
    auto binding=actor->controller;
    if(!binding.release(session,next))return false;
    action_system_.pause(*actor);action_system_.clear_actor_actions(*actor);
    actor->controller=binding;
    controllers_.erase(it);if(local_session_==session)local_session_=0;
    return true;
}
bool SurfaceScene::set_controller(uint64_t id,ControllerKind kind){
    auto* actor=resident_actor(id);
    if(!actor)return false;
    auto binding=actor->controller;
    if(!binding.assign(kind))return false;
    action_system_.pause(*actor);action_system_.clear_actor_actions(*actor);
    actor->controller=binding;return true;
}
void SurfaceScene::erase_resident(ActorRuntime& actor)noexcept{
    const auto actor_id=actor.id;
    if(actor.player_controlled()){
        controllers_.erase(actor.controller.session);
        if(local_session_==actor.controller.session)local_session_=0;
    }
    action_system_.pause(actor);
    action_system_.clear_actor_actions(actor);
    combat_executor_.retire_actor(actor.id);
    for(auto& other:actors_){
        if(other.id==actor_id)continue;
        const bool targeted=other.target_id==actor_id||other.innate_target==actor_id||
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

    spatial_system_.remove_actor(actor_id);
    actors_.erase(actor_id);
    online_slots_.clear();
    spatial_system_.sync_actors(actors_);
}
bool SurfaceScene::unmount_character(uint64_t id)noexcept{
    auto* actor=resident_actor(id);
    if(!actor)return false;
    erase_resident(*actor);return true;
}
uint64_t SurfaceScene::controlled_character(uint64_t session)const{return controllers_.at(session).character;}
uint64_t SurfaceScene::controlling_player(uint64_t session)const{
    const auto* actor=resident_actor(controlled_character(session));return actor?actor->controller.player_id:0;
}
ScenePlacement SurfaceScene::character_placement(uint64_t id)const{
    const auto* actor=resident_actor(id);if(!actor)throw std::invalid_argument("角色未驻留");
    return SurfacePose{actor->pose,{surface_height(*actor),surface_vertical_speed(*actor),surface_support_offset(*actor),actor->jump_motion.air_jump_ready_}};
}
ControllerKind SurfaceScene::character_controller(uint64_t id)const{
    const auto* actor=resident_actor(id);
    if(!actor)throw std::invalid_argument("角色未驻留");
    return actor->controller.kind;
}
void SurfaceScene::bind_local(uint64_t session){
    if(session&&!controllers_.contains(session))throw std::invalid_argument("unknown local session");
    local_session_=session;
}
ActorRuntime* SurfaceScene::accept(uint64_t session,uint64_t sequence){
    const auto it=controllers_.find(session);
    if(it==controllers_.end()||sequence<=it->second.sequence)return nullptr;
    it->second.sequence=sequence;
    auto* actor=resident_actor(it->second.character);
    return actor&&actor->controller.session==session?actor:nullptr;
}

nautilus_error SurfaceScene::submit_player(uint64_t session,uint64_t sequence,Vec3 movement,Vec3 facing,
                                   uint32_t flags,uint32_t action,uint64_t target,bool update_continuous){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_DENIED;
    if(action>=actor_internal_command_base||!valid_input_direction(movement)||!valid_input_direction(facing))return NAUTILUS_INVALID_ARGUMENT;
    // 迟到的可靠动作不能覆盖已经到达的连续输入；两端使用同一入口。
    return ActorInputController::submit_motion(*actor,movement,facing,flags,action,target,update_continuous);
}

nautilus_error SurfaceScene::cancel_player_input(uint64_t session,uint64_t sequence,bool update_continuous){
    auto* actor=accept(session,sequence);
    return actor?ActorInputController::submit_motion(*actor,{}, {},0,actor_cancel_ability_command,0,update_continuous):NAUTILUS_DENIED;
}

bool SurfaceScene::set_aim_ray(Vec3 camera,Vec3 direction){
    if(!local_session_)return false;
    auto& actor=player_actor();
    return set_actor_aim(actor,camera,direction,surface_actor_frame(actor,config_.radius,planet_.height(actor.pose.p)));
}
nautilus_error SurfaceScene::player_aim(uint64_t session,uint64_t seq,Vec3 camera,Vec3 direction){
    auto* actor=accept(session,seq);
    if(!actor||!actor->combat)return NAUTILUS_DENIED;
    return set_actor_aim(*actor,camera,direction,surface_actor_frame(*actor,config_.radius,planet_.height(actor->pose.p)))?NAUTILUS_OK:NAUTILUS_INVALID_ARGUMENT;
}
nautilus_error SurfaceScene::player_bind_slot(uint64_t session,uint64_t seq,uint32_t slot,uint64_t item){
    auto* actor=accept(session,seq);
    return actor?player_assets_.bind_quickslot_item(*actor,slot,item):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_swap_slots(uint64_t session,uint64_t seq,uint32_t first,uint32_t second){
    auto* actor=accept(session,seq);
    if(!actor)return NAUTILUS_DENIED;
    return player_assets_.swap_quickslots(*actor,first,second);
}

nautilus_error SurfaceScene::switch_player_item(uint64_t session,uint64_t sequence,uint64_t item){
    auto* actor=accept(session,sequence);
    return actor?action_system_.queue_switch(*actor,item):NAUTILUS_DENIED;
}

nautilus_error SurfaceScene::equip_player_item(uint64_t session,uint64_t sequence,uint64_t item,int32_t slot){
    auto* actor=accept(session,sequence);
    return actor?player_assets_.equip_item(*actor,item,slot):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::unequip_player_slot(uint64_t session,uint64_t sequence,uint32_t slot,int32_t bag,uint32_t cell){
    auto* actor=accept(session,sequence);
    return actor?player_assets_.unequip_slot(*actor,slot,bag,cell):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::move_player_item(uint64_t session,uint64_t sequence,uint64_t item,uint32_t bag,uint32_t cell){
    auto* actor=accept(session,sequence);
    return actor?inventory_system_.move_item(actor->id,item,bag,cell):NAUTILUS_DENIED;
}

nautilus_error SurfaceScene::player_upgrade(uint64_t session,uint64_t seq,uint64_t id,uint64_t revision){
    auto* actor=accept(session,seq);return actor?world_system_.upgrade_building(*actor,id,revision):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_production_jobs(uint64_t session,uint64_t id,std::vector<nautilus_production_job>& out)const{
    const auto it=controllers_.find(session);const auto* actor=it==controllers_.end()?nullptr:resident_actor(it->second.character);
    return actor?world_system_.production_jobs(*actor,id,out):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_set_access(uint64_t session,uint64_t seq,uint64_t id,uint32_t scope,uint64_t revision){
    auto* actor=accept(session,seq);
    return actor?world_system_.set_building_access(*actor,id,scope,revision):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_grant_access(uint64_t session,uint64_t seq,uint64_t id,uint64_t member,uint32_t rights,uint64_t revision){
    auto* actor=accept(session,seq);
    return actor?world_system_.grant_building_access(*actor,id,member,rights,revision):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_building_access(uint64_t session,uint64_t id,nautilus_asset_access& out,BuildingActions& actions)const{
    const auto it=controllers_.find(session);
    const auto* a=it==controllers_.end()?nullptr:resident_actor(it->second.character);
    return a?world_system_.building_access(*a,id,out,&actions):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_facility_state(uint64_t session,uint64_t id,nautilus_facility_state& out)const{
    const auto it=controllers_.find(session);
    const auto* a=it==controllers_.end()?nullptr:resident_actor(it->second.character);
    return a?world_system_.facility_state(*a,id,out):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_warehouse_items(uint64_t session,uint64_t id,std::vector<nautilus_player_item>& out)const{
    const auto it=controllers_.find(session);
    const auto* a=it==controllers_.end()?nullptr:resident_actor(it->second.character);
    return a?world_system_.warehouse_items(*a,id,out):NAUTILUS_DENIED;
}
nautilus_error SurfaceScene::player_facility(uint64_t session,uint64_t sequence,uint64_t building,
                                    uint32_t op,uint64_t item,uint32_t count){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_DENIED;
    return world_system_.facility_action(*actor,building,op,item,count);
}

nautilus_error SurfaceScene::player_world_action(uint64_t session,uint64_t sequence,uint32_t action){
    auto* actor=accept(session,sequence);
    if(!actor||actor->mode==NAUTILUS_REST)return NAUTILUS_DENIED;
    // 直接采集仍经过共享能力准入，其余资产操作使用原有世界权威入口。
    say(NAUTILUS_WELCOME);
    if(action==NAUTILUS_GATHER_WOOD||action==NAUTILUS_GATHER_STONE){
        const auto result=action_system_.submit_ability({action,0,{},actor->id});
        if(!result)return result.code();
    }else{
        if(action!=NAUTILUS_INTERACT&&action!=NAUTILUS_PLANT&&
           !(action>=NAUTILUS_BUY_BERRY&&action<=NAUTILUS_EQUIP_BASIC_TOOL))return NAUTILUS_INVALID_ARGUMENT;
        dispatch_world_command({action,0,{},actor->id});
    }
    switch(events_.message()){
        case NAUTILUS_FED:case NAUTILUS_COLLECTED:case NAUTILUS_PLANTED:case NAUTILUS_TRADE_DONE:
        case NAUTILUS_TOOL_EQUIPPED:case NAUTILUS_GATHERED:case NAUTILUS_CRAFTED:
        case NAUTILUS_PLACED:case NAUTILUS_REMOVED:return NAUTILUS_OK;
        case NAUTILUS_BAG_FULL:case NAUTILUS_BUILDING_LIMIT:case NAUTILUS_GARDEN_FULL:return NAUTILUS_NO_SPACE;
        case NAUTILUS_SHOP_FAR:case NAUTILUS_NO_BUILDING:return NAUTILUS_OUT_OF_REACH;
        case NAUTILUS_NEED_BERRY:case NAUTILUS_NEED_MATERIALS:case NAUTILUS_RESOURCE_MISSING:return NAUTILUS_NO_MATERIALS;
        case NAUTILUS_FACILITY_OCCUPIED:return NAUTILUS_FACILITY_BUSY;
        case NAUTILUS_PLACE_BLOCKED:case NAUTILUS_TOO_CLOSE:return NAUTILUS_INVALID_PLACEMENT;
        default:return NAUTILUS_DENIED;
    }
}

uint32_t SurfaceScene::player_build(uint64_t session,uint64_t sequence,uint32_t kind,double angle,uint32_t scope){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    return world_system_.place_building(*actor,kind,angle,scope);
}
uint32_t SurfaceScene::player_craft(uint64_t session,uint64_t sequence,uint32_t kind){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    return world_system_.craft(*actor,kind);
}
uint32_t SurfaceScene::player_remove(uint64_t session,uint64_t sequence,uint64_t building){
    auto* actor=accept(session,sequence);
    if(!actor)return NAUTILUS_OWNERSHIP_REQUIRED;
    if(!building)return NAUTILUS_NO_BUILDING;
    return world_system_.remove_building(*actor,building);
}

std::span<const nautilus_action_result> SurfaceScene::action_results(uint64_t session) const{
    const auto it=controllers_.find(session);
    if(it==controllers_.end())return {};
    const auto* actor=resident_actor(it->second.character);
    if(!actor||!actor->control)return {};
    return actor->control->results_;
}

std::optional<SurfaceScene::LocalMotion> SurfaceScene::player_motion(uint64_t session)const{
    const auto it=controllers_.find(session);
    if(it==controllers_.end())return std::nullopt;
    const auto* found=resident_actor(it->second.character);if(!found)return std::nullopt;
    const auto& actor=*found;
    const auto& input=*actor.control;
    LocalMotion out;
    out.id=actor.id;out.pose=actor.pose;
    out.foot=add(combat_executor_.ground_position(actor),scale(actor.pose.p,surface_height(actor)));
    out.state=capture_surface_motion(actor);
    out.movement=input.movement_.value_or(Vec3{});
    return out;
}

void SurfaceScene::network_actors(std::vector<nautilus_actor>& rows,std::vector<std::pair<ActorId,ActorId>>& targets,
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
            const auto base=surface_actor_frame(actor,config_.radius,planet_.height(actor.pose.p)).origin;
            colliders->push_back({base,actor.pose.p,body.radius,body.height,actor.id,actor.kind,actor.presentation_mode(),0});
        }
        rows[count++]=rows[i];
    }
    rows.resize(count);
}

std::optional<SurfaceScene::LocalView> SurfaceScene::player_view(uint64_t session,bool include_actors)const{
    const auto it=controllers_.find(session);
    if(it==controllers_.end())return std::nullopt;
    const auto* found=resident_actor(it->second.character);if(!found)return std::nullopt;
    const auto& actor=*found;
    const auto gold=economy_system_.balance(actor.wallet_id());
    LocalView view{actor.id,tick_,inventory_system_.view(actor.id,gold),inventory_system_.bag_names_for(actor.id),
        player_assets_.attributes_for(actor),world_system_.friendship(),actor.quickslots(),{},actor.pending_item,{}};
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
        view.actor_simulation=encode_surface_actor_snapshot(actor,{v.alive,v.resources.at("stamina"),v.effective_attributes.at("max_stamina"),
            v.effective_attributes.at("movement_speed_mps"),v.faction},worn_items,worn_gears,items);
    }
    if(include_actors){
        std::vector<std::pair<ActorId,ActorId>> targets;
        network_actors(view.visible,targets);
    }
    return view;
}
}
