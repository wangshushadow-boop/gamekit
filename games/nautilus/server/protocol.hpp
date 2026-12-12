#pragma once
#include "nautilus/surface_scene.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <string_view>
#include "interest.hpp"
#include "wire.hpp"
#include "world_projection.hpp"
#include <utility>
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
inline bool command(SurfaceScene& game,uint64_t session,const net::Command& cmd,uint64_t seq,int& result,uint64_t* movement_ack=nullptr,bool update_continuous=true){
    const auto op=cmd.operation();
    const auto* args=cmd.arguments();
    const size_t count=args?args->size():0;
    size_t index=0;
    auto take=[&]<class T>(T& value){
        if(index>=count || !std::in_range<T>(args->Get(index)))return false;
        value=static_cast<T>(args->Get(index++));
        return true;
    };
    auto end=[&]{return index==count;};
    auto vec=[&](unsigned at){return Vec3{cmd.axes()->Get(at),cmd.axes()->Get(at+1),cmd.axes()->Get(at+2)};};
    int64_t id;
    if(op==net::Operation::X && end()){
        result=game.cancel_player_input(session,seq,update_continuous);
        if(!result&&movement_ack&&update_continuous)*movement_ack=seq;
        return true;
    }
    if(op==net::Operation::I){
        const auto move=vec(0),face=vec(3);
        int flags,action;
        if(!(take(flags) && take(action) && take(id))||!end()||
           flags<0||flags>63||id<0||action<0)return false;
        if(!(action==NAUTILUS_ACTION_NONE||action==NAUTILUS_PRIMARY_ACTION||action==NAUTILUS_JUMP||
             action==NAUTILUS_DODGE_FORWARD||(action>=NAUTILUS_HEAVY_ATTACK&&action<=NAUTILUS_QUICKSLOT_4)||
             (action>=NAUTILUS_JUMP_PRESS&&action<=NAUTILUS_SECONDARY_HEAVY_ATTACK)))return false;
        auto rc=game.submit_player(session,seq,move,face,flags,action,id,update_continuous);
        if(!rc&&movement_ack&&update_continuous)*movement_ack=seq;
        if(action||rc)result=rc;
        return true;
    }
    if(op==net::Operation::A){
        const auto camera=vec(0),direction=vec(3);
        if(!end())return false;
        const auto rc=game.player_aim(session,seq,camera,direction);
        if(rc)result=rc;
        return true;
    }
    if(op==net::Operation::J){
        uint32_t action;
        if(!(take(action))||!end()||!world_asset_action(action))return false;
        result=game.player_world_action(session,seq,action);
        return true;
    }
    if(op==net::Operation::K||op==net::Operation::W){
        int slot;
        if(!(take(slot) && take(id))||slot<0||slot>=NAUTILUS_QUICKSLOT_COUNT||id<0||!end())return false;
        if(op==net::Operation::W&&id>=NAUTILUS_QUICKSLOT_COUNT)return false;
        result=op==net::Operation::K?game.player_bind_slot(session,seq,slot,id):game.player_swap_slots(session,seq,slot,static_cast<uint32_t>(id));
        return true;
    }
    if(op==net::Operation::E){
        int slot;
        if(!(take(id) && take(slot))||id<=0||slot<0||slot>=NAUTILUS_SLOT_COUNT||!end())return false;
        result=game.equip_player_item(session,seq,id,slot);
        return true;
    }
    if(op==net::Operation::U||op==net::Operation::M){
        int bag;
        int64_t cell;
        if(!(take(id) && take(bag) && take(cell))||cell< -1||cell>=UINT32_MAX||!end())return false;
        if(op==net::Operation::U){
            if(id<0||id>=NAUTILUS_SLOT_COUNT||bag< -1)return false;
            result=game.unequip_player_slot(session,seq,static_cast<uint32_t>(id),bag,static_cast<uint32_t>(cell));
        }else{
            if(id<=0||bag<0)return false;
            result=game.move_player_item(session,seq,id,bag,static_cast<uint32_t>(cell));
        }
        return true;
    }
    if(op==net::Operation::L){
        uint64_t building,revision;if(!(take(building) && take(revision))||!building||!revision||!end())return false;
        result=game.player_upgrade(session,seq,building,revision);return true;
    }
    if(op==net::Operation::P||op==net::Operation::G){
        uint64_t building,revision,member=0;uint32_t value;
        if(!(take(building))||!building)return false;
        if(op==net::Operation::G&&(!(take(member))||!member))return false;
        if(!(take(value) && take(revision))||!revision||!end())return false;
        result=op==net::Operation::P?game.player_set_access(session,seq,building,value,revision):
            game.player_grant_access(session,seq,building,member,value,revision);
        return true;
    }
    if(!(take(id))||id<0)return false;
    if(op==net::Operation::F){
        int action,count;
        int64_t item;
        if(!(take(action) && take(item) && take(count))||!end()||item<0||!((action>=NAUTILUS_DEPOSIT&&action<=NAUTILUS_CLAIM_JOB)||action==NAUTILUS_USE_PILL||action==NAUTILUS_CANCEL_JOB)||count<0||count>999||(!id&&action!=NAUTILUS_USE_PILL))return false;
        result=game.player_facility(session,seq,id,action,item,count);
        return true;
    }
    if(op==net::Operation::B){
        uint32_t scope;
        if(id<1||id>UINT32_MAX||!game.building_definition(static_cast<uint32_t>(id))||!(take(scope))||scope>NAUTILUS_ASSET_SHARED||!end())return false;
        result=game.player_build(session,seq,id,0,scope);return true;
    }
    if(!id||!end())return false;
    if(op==net::Operation::S)result=game.switch_player_item(session,seq,id);
    else if(op==net::Operation::C&&id<=UINT32_MAX&&game.building_definition(static_cast<uint32_t>(id)))result=game.player_craft(session,seq,id);
    else if(op==net::Operation::R)result=game.player_remove(session,seq,id);
    else return false;
    return true;
}
// 仅投影当前会话可见的实体、设施和资产。
inline void snapshot(Projection& out,SurfaceScene& g,const SurfaceScene::LocalView& view,int seat,int result,const InterestWorld& world,
                     const Interest& interest,size_t online,std::span<const nautilus_impact> impacts,bool include_map,uint64_t movement_ack,uint64_t session){
    out.field("self",view.self);out.field("seat",seat);out.field("ack",movement_ack);
    out.field("tick",view.tick);out.field("result",result);out.field("gold",view.inventory.state.gold);
    out.field("day",g.day_fraction());out.field("weather",g.planet_state().weather);
    out.field("online_count",online);
    out.list("entered",interest.entered);out.list("left",interest.left);out.list("players",interest.players);
    if(include_map){
        out.list("asset_commands",asset_commands);out.list("world_asset_actions",world_asset_actions);
        out.map("map",[&]{
            const auto planet=g.planet_state();const auto& cfg=g.movement_config();
            out.field("seed",planet.seed);out.field("planet_id",g.planet_id());out.field("style",planet.style);out.field("radius",g.radius());
            out.field("sprint_speed",cfg.sprint_speed);out.field("crouch_speed",cfg.crouch_speed);
            out.field("width",planet.width);out.field("height",planet.height);out.field("player_radius",cfg.player_radius_m);
            out.field("gravity",cfg.gravity);out.field("collision_revision",g.physics_scene_revision());
            out.array("visuals",[&]{
                out.row("",false);
                for(uint32_t id=1;id<=g.gear_count();++id){
                    nautilus_gear_info info{};g.gear_info(id,info);out.row(info.visual,bool(info.occupies_off_hand));
                }
            });
            out.rows("build_catalog",g.building_definitions(),[&](const auto& b){out.map([&]{out.field("kind",b.kind);out.field("name",b.name);});});
            out.rows("terrain",g.terrain(),[&](auto& x){out.row(x.height_m,x.surface);});
            out.rows("scenery",g.scenery(),[&](auto& x){out.row(x.p,x.kind,x.radius_m);});
            out.rows("resources",g.resources(),[&](auto& x){out.row(x.p,x.kind,g.resource_radius(x.kind));});
        });
    }
    out.rows("impacts",impacts,[&](auto& x){
        out.row(x.event_id,x.tick,x.attacker_id,x.target_id,x.p,x.direction,x.contact_world,x.damage,x.flags,x.attacker_kind,x.target_kind,x.gear);
    });
    const auto& a=view.attributes;
    out.map("attributes",[&]{
        out.field("health",a.health);out.field("max_health",a.max_health);out.field("stamina",a.stamina);out.field("max_stamina",a.max_stamina);
        out.field("attack",a.attack);out.field("defense",a.defense);out.field("speed",a.movement_speed_mps);
    });
    out.field("friendship",view.friendship);out.field("bag_slots",view.inventory.state.bag_slots);
    out.list("bag_names",view.bag_names);out.list("slots",view.slots);out.list("slot_gears",view.slot_gears);
    out.field("movement_scale",view.movement_scale);out.field("surface_scale",view.surface_scale);
    out.field("actor_simulation",view.actor_simulation);out.field("pending_item",view.pending);
    out.rows("items",view.inventory.items,[&](auto& x){out.row(x.id,x.definition_id,x.name,x.quantity,x.slot,x.target_slot,x.bag_index,x.slot_index);});
    out.rows("actors",interest.updates,[&](auto id){
        const auto index=world.indices.at(id);
        const auto& x=world.actors[index];const auto& col=world.colliders[index];
        out.row(x.id,x.p,x.f,x.kind,x.mode,x.hp,x.max_health,col.base,col.radius,col.height,g.can_attack_actor(view.self,x.id));
    });
    out.array("combat",[&]{
        for(auto id:interest.updates){
            const auto it=world.combat_indices.find(id);
            if(it==world.combat_indices.end())continue;
            const auto& x=world.combat[it->second];
            out.map([&]{
#define FIELD(k) out.field(#k,x.k)
                FIELD(id);FIELD(world_origin);FIELD(height_m);FIELD(stance);FIELD(dodge_phase);FIELD(moving);
                FIELD(flags);FIELD(stage);FIELD(gear);FIELD(elapsed_s);FIELD(duration_s);FIELD(windup_s);
                FIELD(active_s);FIELD(charge);FIELD(prepare);FIELD(jump);FIELD(evade_direction);
                FIELD(serial);FIELD(action_direction);FIELD(pose_phase);FIELD(guard_phase);FIELD(guard_gear);
                FIELD(primary_gear);FIELD(primary_binding);FIELD(secondary_gear);FIELD(secondary_binding);FIELD(switch_phase);
                FIELD(animation);FIELD(guard_animation);FIELD(aim_animation);FIELD(switch_animation);
#undef FIELD
                out.list("gears",x.gears);
            });
        }
    });
    out.rows("resources",g.resources(),[&](auto& x){out.value(int(x.ready>0));});
    out.rows("bushes",g.bush_view(),[&](auto& x){out.row(x.p,int(x.ready>0));});
    out.rows("buildings",g.buildings(),[&](auto& x){out.row(x.id,x.kind,x.p,x.f,g.building_radius(x.kind));});
    out.array("facilities",[&]{
        for(const auto& b:g.buildings()){
            nautilus_asset_access access{};BuildingActions actions{};
            if(g.player_building_access(session,b.id,access,actions)!=NAUTILUS_OK)continue;
            const auto& def=*g.building_definition(b.kind);
            out.map([&]{
                out.field("id",b.id);out.field("kind",b.kind);out.field("name",def.name);
                out.field("capability",def.capability());out.field("owner",access.owner);out.field("organization",access.organization);
                out.field("scope",access.scope);out.field("revision",access.revision);out.field("permissions",access.permissions);
                out.field("level",access.level);out.field("max_level",access.max_level);
                out.map("actions",[&]{
                    out.field("remove",actions.remove);out.field("upgrade",actions.upgrade);out.field("grant",actions.grant);
                    out.field("deposit",actions.deposit);out.field("withdraw",actions.withdraw);out.field("start_job",actions.start_job);
                    out.array("scopes",[&]{for(size_t i=0;i<actions.change_scope.size();++i)if(actions.change_scope[i])out.value(i);});
                });
                nautilus_facility_state state{};
                if(g.player_facility_state(session,b.id,state)!=NAUTILUS_OK)return;
#define FIELD(k) out.field(#k,state.k)
                FIELD(phase);FIELD(capacity);FIELD(remaining_ms);FIELD(job_id);FIELD(initiator);FIELD(claimable);
                FIELD(cancellable);FIELD(output_count);FIELD(job_count);FIELD(job_capacity);
#undef FIELD
                std::vector<nautilus_production_job> jobs;
                if(g.player_production_jobs(session,b.id,jobs)==NAUTILUS_OK)
                    out.rows("jobs",jobs,[&](const auto& j){out.map([&]{
                        out.field("id",j.job_id);out.field("phase",j.phase);out.field("initiator",j.initiator);out.field("ready_at_ms",j.ready_at_ms);
                        out.field("claimable",j.claimable);out.field("cancellable",j.cancellable);out.field("output_count",j.output_count);
                    });});
                std::vector<nautilus_player_item> items;
                if(def.warehouse&&g.player_warehouse_items(session,b.id,items)==NAUTILUS_OK)
                    out.rows("items",items,[&](const auto& x){out.row(x.id,x.definition_id,x.name,x.quantity);});
            });
        }
    });
    std::vector<nautilus_arrow> arrows(g.arrow_count());g.read_arrows(arrows);
    out.rows("arrows",arrows,[&](const auto& x){out.row(x.id,x.p,x.direction);});
}
}
