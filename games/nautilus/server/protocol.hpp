#pragma once
#include "nautilus/surface_scene.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <string_view>
#include "interest.hpp"
#include <sstream>

namespace nautilus::lan {
// 资产请求信封和首次快照使用同一份协议目录。
inline constexpr auto asset_commands=std::to_array<std::string_view>({
    "K","W","E","U","M","P","G","F","C","B","R","J","O","L"
});
inline constexpr auto world_asset_actions=std::to_array<uint32_t>({
    NAUTILUS_INTERACT,NAUTILUS_PLANT,NAUTILUS_BUY_BERRY,NAUTILUS_SELL_BERRY,NAUTILUS_BUY_SEED,
    NAUTILUS_BUY_TOOL,NAUTILUS_EQUIP_TOOL,NAUTILUS_GATHER_WOOD,NAUTILUS_GATHER_STONE,
    NAUTILUS_CRAFT_BENCH,NAUTILUS_CRAFT_CABIN,NAUTILUS_PLACE_BENCH,NAUTILUS_PLACE_CABIN,
    NAUTILUS_REMOVE_BUILDING,NAUTILUS_EQUIP_BASIC_TOOL
});
inline bool asset_command(std::string_view op){
    return std::ranges::find(asset_commands,op)!=asset_commands.end();
}
inline bool world_asset_action(uint32_t action){
    return std::ranges::find(world_asset_actions,action)!=world_asset_actions.end();
}
// 一条连接只能操作绑定的会话。只允许名单中的动作，不传位置、伤害或资产余额。
inline bool command(SurfaceScene& game,uint64_t session,const std::string& line,int& result,uint64_t* movement_ack=nullptr,bool update_continuous=true){
    std::istringstream in(line);
    std::string op;
    int64_t seq,id;
    if(!(in>>op>>seq)||seq<=0)return false;
    auto end=[&]{return (in>>std::ws).eof();};
    if(op=="X" && end()){
        result=game.cancel_player_input(session,seq,update_continuous);
        if(!result&&movement_ack&&update_continuous)*movement_ack=seq;
        return true;
    }
    if(op=="I"){
        Vec3 move{},face{};
        int flags,action;
        if(!(in>>move.x>>move.y>>move.z>>face.x>>face.y>>face.z>>flags>>action>>id)||!end()||
           flags<0||flags>63||id<0||action<0)return false;
        if(!(action==NAUTILUS_ACTION_NONE||action==NAUTILUS_PRIMARY_ACTION||action==NAUTILUS_JUMP||
             action==NAUTILUS_DODGE_FORWARD||(action>=NAUTILUS_HEAVY_ATTACK&&action<=NAUTILUS_QUICKSLOT_4)||
             (action>=NAUTILUS_JUMP_PRESS&&action<=NAUTILUS_SECONDARY_HEAVY_ATTACK)))return false;
        auto rc=game.submit_player(session,seq,move,face,flags,action,id,update_continuous);
        if(!rc&&movement_ack&&update_continuous)*movement_ack=seq;
        if(action||rc)result=rc;
        return true;
    }
    if(op=="A"){
        Vec3 camera,direction;
        if(!(in>>camera.x>>camera.y>>camera.z>>direction.x>>direction.y>>direction.z)||!end())return false;
        const auto rc=game.player_aim(session,seq,camera,direction);
        if(rc)result=rc;
        return true;
    }
    if(op=="J"){
        uint32_t action;
        if(!(in>>action)||!end()||!world_asset_action(action))return false;
        result=game.player_world_action(session,seq,action);
        return true;
    }
    if(op=="K"||op=="W"){
        int slot;
        if(!(in>>slot>>id)||slot<0||slot>=NAUTILUS_QUICKSLOT_COUNT||id<0||!end())return false;
        if(op=="W"&&id>=NAUTILUS_QUICKSLOT_COUNT)return false;
        result=op=="K"?game.player_bind_slot(session,seq,slot,id):game.player_swap_slots(session,seq,slot,static_cast<uint32_t>(id));
        return true;
    }
    if(op=="E"){
        int slot;
        if(!(in>>id>>slot)||id<=0||slot<0||slot>=NAUTILUS_SLOT_COUNT||!end())return false;
        result=game.equip_player_item(session,seq,id,slot);
        return true;
    }
    if(op=="U"||op=="M"){
        int bag;
        int64_t cell;
        if(!(in>>id>>bag>>cell)||cell< -1||cell>=UINT32_MAX||!end())return false;
        if(op=="U"){
            if(id<0||id>=NAUTILUS_SLOT_COUNT||bag< -1)return false;
            result=game.unequip_player_slot(session,seq,static_cast<uint32_t>(id),bag,static_cast<uint32_t>(cell));
        }else{
            if(id<=0||bag<0)return false;
            result=game.move_player_item(session,seq,id,bag,static_cast<uint32_t>(cell));
        }
        return true;
    }
    if(op=="L"){
        uint64_t building,revision;if(!(in>>building>>revision)||!building||!revision||!end())return false;
        result=game.player_upgrade(session,seq,building,revision);return true;
    }
    if(op=="P"||op=="G"){
        uint64_t building,revision,member=0;uint32_t value;
        if(!(in>>building)||!building)return false;
        if(op=="G"&&(!(in>>member)||!member))return false;
        if(!(in>>value>>revision)||!revision||!end())return false;
        result=op=="P"?game.player_set_access(session,seq,building,value,revision):
            game.player_grant_access(session,seq,building,member,value,revision);
        return true;
    }
    if(!(in>>id)||id<0)return false;
    if(op=="F"){
        int action,count;
        int64_t item;
        if(!(in>>action>>item>>count)||!end()||item<0||!((action>=NAUTILUS_DEPOSIT&&action<=NAUTILUS_CLAIM_JOB)||action==NAUTILUS_USE_PILL||action==NAUTILUS_CANCEL_JOB)||count<0||count>999||(!id&&action!=NAUTILUS_USE_PILL))return false;
        result=game.player_facility(session,seq,id,action,item,count);
        return true;
    }
    if(op=="B"){
        uint32_t scope;
        if(id<1||id>UINT32_MAX||!game.building_definition(static_cast<uint32_t>(id))||!(in>>scope)||scope>NAUTILUS_ASSET_SHARED||!end())return false;
        result=game.player_build(session,seq,id,0,scope);return true;
    }
    if(!id||!end())return false;
    if(op=="S")result=game.switch_player_item(session,seq,id);
    else if(op=="C"&&id<=UINT32_MAX&&game.building_definition(static_cast<uint32_t>(id)))result=game.player_craft(session,seq,id);
    else if(op=="R")result=game.player_remove(session,seq,id);
    else return false;
    return true;
}
inline std::ostream& operator<<(std::ostream& o,Vec3 p){
    return o<<'['<<p.x<<','<<p.y<<','<<p.z<<']';
}
// 快速位置包只传显示位置和链路确认；完整角色状态仅通过可靠权威基线发送。
inline void write_motion_packet(std::ostream& o,uint64_t tick,const SurfaceScene::LocalMotion& motion,
                                uint64_t movement_ack,uint64_t reliable_ack){
    o<<std::setprecision(11)<<"{\"tick\":"<<tick<<",\"motion\":["<<motion.id<<','<<motion.pose.p<<','<<motion.pose.f
     <<','<<motion.foot<<','<<motion.state.height_m<<','<<movement_ack<<','<<reliable_ack<<"]}";
}
// 公共角色只发可见状态和装备模板。物品实例与钱包只从当前会话读取。
inline std::string snapshot(SurfaceScene& g,const SurfaceScene::LocalView& view,int seat,int result,const InterestWorld& world,
                            const Interest& interest,size_t online,std::span<const nautilus_impact> impacts,bool include_map,uint64_t movement_ack,uint64_t session){
    std::ostringstream o;
    o<<std::setprecision(11)<<"{\"self\":"<<view.self<<",\"seat\":"<<seat
     <<",\"ack\":"<<movement_ack<<",\"tick\":"<<view.tick<<",\"result\":"<<result<<",\"gold\":"<<view.inventory.state.gold
     <<",\"day\":"<<g.day_fraction()<<",\"weather\":"<<g.planet_state().weather;
    auto rows=[&](const char* name,const auto& data,auto write){
        o<<','<<std::quoted(name)<<":[";
        bool first=true;
        for(const auto& row:data){
            if(!first)o<<',';
            first=false;
            write(row);
        }
        o<<']';
    };
    o<<",\"online_count\":"<<online;
    rows("entered",interest.entered,[&](auto id){o<<id;});
    rows("left",interest.left,[&](auto id){o<<id;});
    rows("players",interest.players,[&](auto id){o<<id;});
    if(include_map){
        rows("asset_commands",asset_commands,[&](auto op){o<<std::quoted(op);});
        rows("world_asset_actions",world_asset_actions,[&](auto action){o<<action;});
        const auto planet=g.planet_state();
        o<<",\"map\":{\"seed\":"<<planet.seed<<",\"planet_id\":"<<g.planet_id()<<",\"style\":"<<planet.style<<",\"radius\":"<<g.radius();
        const auto& cfg=g.movement_config();
        o<<",\"sprint_speed\":"<<cfg.sprint_speed<<",\"crouch_speed\":"<<cfg.crouch_speed
         <<",\"width\":"<<planet.width<<",\"height\":"<<planet.height
         <<",\"player_radius\":"<<cfg.player_radius_m<<",\"gravity\":"<<cfg.gravity
         <<",\"collision_revision\":"<<g.physics_scene_revision();
        o<<",\"visuals\":[[\"\",false]";
        for(uint32_t id=1;id<=g.gear_count();++id){
            nautilus_gear_info info{};
            g.gear_info(id,info);
            o<<",["<<std::quoted(info.visual)<<','<<(info.occupies_off_hand?"true":"false")<<']';
        }
        o<<']';
        rows("build_catalog",g.building_definitions(),[&](const auto& b){o<<"{\"kind\":"<<b.kind<<",\"name\":"<<std::quoted(b.name)<<'}';});
        rows("terrain",g.terrain(),[&](auto& x){o<<'['<<x.height_m<<','<<x.surface<<']';});
        rows("scenery",g.scenery(),[&](auto& x){o<<'['<<x.p<<','<<x.kind<<','<<x.radius_m<<']';});
        rows("resources",g.resources(),[&](auto& x){o<<'['<<x.p<<','<<x.kind<<','<<g.resource_radius(x.kind)<<']';});
        o<<'}';
    }
    rows("impacts",impacts,[&](auto& x){
        o<<'['<<x.event_id<<','<<x.tick<<','<<x.attacker_id<<','<<x.target_id<<','<<x.p<<','<<x.direction
         <<','<<x.contact_world<<','<<x.damage<<','<<x.flags<<','<<x.attacker_kind<<','<<x.target_kind<<','<<x.gear<<']';
    });
    const auto& a=view.attributes;
    o<<",\"attributes\":{\"health\":"<<a.health<<",\"max_health\":"<<a.max_health
     <<",\"stamina\":"<<a.stamina<<",\"max_stamina\":"<<a.max_stamina<<",\"attack\":"<<a.attack
     <<",\"defense\":"<<a.defense<<",\"speed\":"<<a.movement_speed_mps<<"},\"friendship\":"<<view.friendship
     <<",\"bag_slots\":"<<view.inventory.state.bag_slots;
    rows("bag_names",view.bag_names,[&](auto& name){o<<std::quoted(name);});
    rows("slots",view.slots,[&](auto id){o<<id;});
    rows("slot_gears",view.slot_gears,[&](auto gear){o<<gear;});
    o<<",\"movement_scale\":"<<view.movement_scale<<",\"surface_scale\":"<<view.surface_scale;
    o<<",\"actor_simulation\":"<<std::quoted(view.actor_simulation);
    o<<",\"pending_item\":"<<view.pending;
    rows("items",view.inventory.items,[&](auto& x){
        o<<'['<<x.id<<','<<std::quoted(x.definition_id)<<','<<std::quoted(x.name)<<','<<x.quantity<<','<<x.slot<<','<<x.target_slot<<','<<x.bag_index<<','<<x.slot_index<<']';
    });
    rows("actors",interest.updates,[&](auto id){
        const auto& x=world.actors[world.indices.at(id)];
        const auto& collider=world.colliders[world.indices.at(id)];
        o<<'['<<x.id<<','<<x.p<<','<<x.f<<','<<x.kind<<','<<x.mode<<','<<x.hp<<','<<x.max_health
         <<','<<collider.base<<','<<collider.radius<<','<<collider.height<<','<<g.can_attack_actor(view.self,x.id)<<']';
    });
    std::vector<size_t> combat;
    for(auto id:interest.updates)if(auto it=world.combat_indices.find(id);it!=world.combat_indices.end())combat.push_back(it->second);
    rows("combat",combat,[&](size_t index){
        const auto& x=world.combat[index];
        o<<"{\"id\":"<<x.id;
#define FIELD(k) o<<",\"" #k "\":"<<x.k
        FIELD(world_origin);FIELD(height_m);FIELD(stance);FIELD(dodge_phase);FIELD(moving);
        FIELD(flags);FIELD(stage);FIELD(gear);FIELD(elapsed_s);FIELD(duration_s);FIELD(windup_s);
        FIELD(active_s);FIELD(charge);FIELD(prepare);FIELD(jump);FIELD(evade_direction);
        FIELD(serial);FIELD(action_direction);FIELD(pose_phase);FIELD(guard_phase);FIELD(guard_gear);
        FIELD(primary_gear);FIELD(primary_binding);FIELD(secondary_gear);FIELD(secondary_binding);FIELD(switch_phase);
#undef FIELD
        o<<",\"animation\":"<<std::quoted(x.animation)<<",\"guard_animation\":"<<std::quoted(x.guard_animation)
         <<",\"aim_animation\":"<<std::quoted(x.aim_animation)<<",\"switch_animation\":"<<std::quoted(x.switch_animation);
        rows("gears",x.gears,[&](auto id){o<<id;});
        o<<'}';
    });
    rows("resources",g.resources(),[&](auto& x){o<<int(x.ready>0);});
    rows("bushes",g.bush_view(),[&](auto& x){o<<'['<<x.p<<','<<int(x.ready>0)<<']';});
    rows("buildings",g.buildings(),[&](auto& x){o<<'['<<x.id<<','<<x.kind<<','<<x.p<<','<<x.f<<','<<g.building_radius(x.kind)<<']';});
    // 设施内容仅按本会话的实际距离和 VIEW 权限投影，不进入公开地图。
    o<<",\"facilities\":[";
    bool first_facility=true;
    for(const auto& building:g.buildings()){
        nautilus_asset_access access{};BuildingActions actions{};
        if(g.player_building_access(session,building.id,access,actions)!=NAUTILUS_OK)continue;
        if(!first_facility)o<<',';first_facility=false;
        const auto& definition=*g.building_definition(building.kind);
        o<<"{\"id\":"<<building.id<<",\"kind\":"<<building.kind<<",\"name\":"<<std::quoted(definition.name)
         <<",\"capability\":"<<static_cast<uint32_t>(definition.capability())<<",\"owner\":"<<access.owner
         <<",\"organization\":"<<access.organization<<",\"scope\":"<<access.scope<<",\"revision\":"<<access.revision<<",\"permissions\":"<<access.permissions
         <<",\"level\":"<<access.level<<",\"max_level\":"<<access.max_level;
        o<<",\"actions\":{\"remove\":"<<actions.remove<<",\"upgrade\":"<<actions.upgrade<<",\"grant\":"<<actions.grant
         <<",\"deposit\":"<<actions.deposit<<",\"withdraw\":"<<actions.withdraw<<",\"start_job\":"<<actions.start_job<<",\"scopes\":[";
        bool first_scope=true;
        for(size_t scope=0;scope<actions.change_scope.size();++scope)if(actions.change_scope[scope]){
            if(!first_scope)o<<',';
            o<<scope;first_scope=false;
        }
        o<<"]}";
        nautilus_facility_state state{};
        if(g.player_facility_state(session,building.id,state)==NAUTILUS_OK){
            o<<",\"phase\":"<<state.phase<<",\"capacity\":"<<state.capacity<<",\"remaining_ms\":"<<state.remaining_ms
             <<",\"job_id\":"<<state.job_id<<",\"initiator\":"<<state.initiator<<",\"claimable\":"<<state.claimable<<",\"cancellable\":"<<state.cancellable
             <<",\"output_count\":"<<state.output_count<<",\"job_count\":"<<state.job_count<<",\"job_capacity\":"<<state.job_capacity;
            std::vector<nautilus_production_job> jobs;
            if(g.player_production_jobs(session,building.id,jobs)==NAUTILUS_OK)
                rows("jobs",jobs,[&](const auto& j){o<<"{\"id\":"<<j.job_id<<",\"phase\":"<<j.phase<<",\"initiator\":"<<j.initiator
                    <<",\"ready_at_ms\":"<<j.ready_at_ms<<",\"claimable\":"<<j.claimable<<",\"cancellable\":"<<j.cancellable<<",\"output_count\":"<<j.output_count<<'}';});
            std::vector<nautilus_player_item> stored;
            if(definition.warehouse&&g.player_warehouse_items(session,building.id,stored)==NAUTILUS_OK)
                rows("items",stored,[&](const auto& x){o<<'['<<x.id<<','<<std::quoted(x.definition_id)<<','<<std::quoted(x.name)<<','<<x.quantity<<']';});
        }
        o<<'}';
    }
    o<<']';
    std::vector<nautilus_arrow> arrows(g.arrow_count());
    g.read_arrows(arrows);
    rows("arrows",arrows,[&](auto& x){o<<'['<<x.id<<','<<x.p<<','<<x.direction<<']';});
    o<<"}\n";
    return o.str();
}
}
