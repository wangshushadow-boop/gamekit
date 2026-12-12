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
// 在网络边界校验并复制参数。消息在网络包释放后仍可独立执行。
inline std::optional<input::Command> decode_input(const net::Command& cmd,bool continuous){
    const auto op=cmd.operation();
    const auto* args=cmd.arguments();
    const auto n=args?args->size():0;
    auto vec=[&](unsigned i){return Vec3{cmd.axes()->Get(i),cmd.axes()->Get(i+1),cmd.axes()->Get(i+2)};};
    if(op==net::Operation::X&&!n)return input::Cancel{cmd.sequence(),continuous};
    if(op==net::Operation::S&&n==1&&args->Get(0)>0)return input::Switch{uint64_t(args->Get(0))};
    if(!cmd.axes()||cmd.axes()->size()!=6)return {};
    if(op==net::Operation::A&&!n)return input::Aim{vec(0),vec(3),cmd.sequence()};
    if(op!=net::Operation::I||n!=3)return {};
    const auto flags=args->Get(0),action=args->Get(1),id=args->Get(2);
    if(flags<0||flags>63||id<0||action<0)return {};
    if(!(action==NAUTILUS_ACTION_NONE||action==NAUTILUS_PRIMARY_ACTION||action==NAUTILUS_JUMP||
         action==NAUTILUS_DODGE_FORWARD||(action>=NAUTILUS_HEAVY_ATTACK&&action<=NAUTILUS_QUICKSLOT_4)||
         (action>=NAUTILUS_JUMP_PRESS&&action<=NAUTILUS_SECONDARY_HEAVY_ATTACK)))return {};
    return input::Move{vec(0),vec(3),uint32_t(flags),uint32_t(action),uint64_t(id),cmd.sequence(),continuous};
}

inline std::optional<asset::Request> decode_asset(const net::Command& cmd){
    using Op=net::Operation;
    const auto op=cmd.operation();
    const auto* args=cmd.arguments();
    const size_t count=args?args->size():0;
    size_t index=0;
    auto take=[&]<class T>(T& value){
        if(index>=count||!std::in_range<T>(args->Get(index)))return false;
        value=static_cast<T>(args->Get(index++));
        return true;
    };
    auto end=[&]{return index==count;};
    uint64_t id,revision,other;
    uint32_t value,slot;
    if(op==Op::O){
        if(!take(value)||!take(id)||!take(slot)||!end())return {};
        return asset::Organization{value,id,slot};
    }
    if(op==Op::J){
        if(!take(value)||!end()||!world_asset_action(value))return {};
        return asset::Command{asset::Action{value}};
    }
    if(op==Op::K||op==Op::W){
        if(!take(slot)||slot>=NAUTILUS_QUICKSLOT_COUNT||!take(id)||!end())return {};
        if(op==Op::K)return asset::Command{asset::Bind{slot,id}};
        if(id>=NAUTILUS_QUICKSLOT_COUNT)return {};
        return asset::Command{asset::Swap{slot,uint32_t(id)}};
    }
    if(!take(id))return {};
    if(op==Op::E){
        if(!id||!take(slot)||slot>=NAUTILUS_SLOT_COUNT||!end())return {};
        return asset::Command{asset::Equip{id,slot}};
    }
    if(op==Op::U||op==Op::M){
        int32_t bag;int64_t cell;
        if(!take(bag)||!take(cell)||!end()||cell< -1||cell>=UINT32_MAX)return {};
        if(op==Op::U){
            if(id>=NAUTILUS_SLOT_COUNT||bag< -1)return {};
            return asset::Command{asset::Unequip{uint32_t(id),bag,uint32_t(cell)}};
        }
        if(!id||bag<0)return {};
        return asset::Command{asset::Move{id,uint32_t(bag),uint32_t(cell)}};
    }
    if(op==Op::F){
        uint32_t amount;
        if(!take(value)||!take(other)||!take(amount)||!end()||amount>999||
           !((value>=NAUTILUS_DEPOSIT&&value<=NAUTILUS_CLAIM_JOB)||value==NAUTILUS_USE_PILL||
             value==NAUTILUS_CANCEL_JOB)||(!id&&value!=NAUTILUS_USE_PILL))return {};
        return asset::Command{asset::Facility{id,value,other,amount}};
    }
    if(!id)return {};
    if(op==Op::L&&take(revision)&&revision&&end())return asset::Command{asset::Upgrade{id,revision}};
    if(op==Op::P||op==Op::G){
        if(op==Op::G&&(!take(other)||!other))return {};
        if(!take(value)||!take(revision)||!revision||!end())return {};
        if(op==Op::P)return asset::Command{asset::Access{id,value,revision}};
        return asset::Command{asset::Grant{id,other,value,revision}};
    }
    if(op==Op::B&&id<=UINT32_MAX&&take(value)&&value<=NAUTILUS_ASSET_SHARED&&end())
        return asset::Command{asset::Build{uint32_t(id),value}};
    if(op==Op::C&&id<=UINT32_MAX&&end())return asset::Command{asset::Craft{uint32_t(id)}};
    if(op==Op::R&&end())return asset::Command{asset::Remove{id}};
    return {};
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
