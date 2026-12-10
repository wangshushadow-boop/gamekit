#pragma once
#include "nautilus/nautilus_game.hpp"
#include <iomanip>
#include "interest.hpp"
#include <sstream>

namespace nautilus::lan {
// 一条连接只能操作绑定的会话。只允许名单中的动作，不传位置、伤害或资产余额。
inline bool command(Game& game,uint64_t session,const std::string& line,int& result,uint64_t* movement_ack=nullptr,bool update_continuous=true){
    std::istringstream in(line);
    std::string op;
    int64_t seq,id;
    if(!(in>>op>>seq)||seq<=0)return false;
    auto end=[&]{return (in>>std::ws).eof();};
    if(op=="X" && end()){
        result=game.cancel_player_input(session,seq);
        if(!result&&movement_ack)*movement_ack=seq;
        return true;
    }
    if(op=="I"){
        Vec3 move{},face{};
        int flags,action;
        if(!(in>>move.x>>move.y>>move.z>>face.x>>face.y>>face.z>>flags>>action>>id)||!end()||
           flags<0||flags>63||id<0||action<0)return false;
        if(!(action<=NAUTILUS_BUY_TOOL||action==NAUTILUS_GATHER_WOOD||action==NAUTILUS_GATHER_STONE||
             action==NAUTILUS_DODGE_FORWARD||(action>=NAUTILUS_HEAVY_ATTACK&&action<=NAUTILUS_QUICKSLOT_4)||
             (action>=NAUTILUS_JUMP_PRESS&&action<=NAUTILUS_SECONDARY_HEAVY_ATTACK)))return false;
        auto rc=game.submit_player(session,seq,move,face,flags,action,id,update_continuous);
        if(!rc&&movement_ack)*movement_ack=seq;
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
    if(!(in>>id)||id<=0)return false;
    if(op=="F"){
        int action,count;
        int64_t item;
        if(!(in>>action>>item>>count)||!end()||item<0||action<1||action>6||count<1||count>999)return false;
        result=game.player_facility(session,seq,id,action,item,count);
        return true;
    }
    if(!end())return false;
    if(op=="S")result=game.switch_player_item(session,seq,id);
    else if(op=="C"&&id<=5)result=game.player_craft(session,seq,id);
    else if(op=="B"&&id<=5)result=game.player_build(session,seq,id,0);
    else if(op=="R")result=game.player_remove(session,seq,id);
    else return false;
    return true;
}
inline std::ostream& operator<<(std::ostream& o,Vec3 p){
    return o<<'['<<p.x<<','<<p.y<<','<<p.z<<']';
}
// 快速位置包与可靠快照复用完全相同的运动状态布局，不根据显示高度猜测动作。
inline void write_motion_state(std::ostream& o,const Game::LocalMotion& motion){
    const auto& s=motion.state;
    o<<'['<<s.height_m<<','<<s.vertical_speed_mps<<','<<s.support_offset_m<<','<<s.air_jump_ready
     <<','<<s.air_jump_press<<','<<s.jump_charge_s<<','<<s.dodge_command<<','<<s.dodge_elapsed_s
     <<','<<s.dodge_duration_s<<','<<s.dodge_distance_m<<','<<s.dodge_direction<<','<<s.dodge_serial<<",[";
    for(size_t i=0;i<motion.dodge_curve.size();++i){if(i)o<<',';o<<motion.dodge_curve[i];}
    o<<"],"<<motion.charge_allowed<<','<<motion.blocked<<','<<motion.movement_scale<<','<<motion.stance
     <<','<<motion.aiming<<','<<motion.movement<<','<<motion.facing<<']';
}
inline void write_motion_packet(std::ostream& o,uint64_t tick,const Game::LocalMotion& motion,
                                uint64_t movement_ack,uint64_t reliable_ack){
    o<<std::setprecision(11)<<"{\"tick\":"<<tick<<",\"motion\":["<<motion.id<<','<<motion.pose.p<<','<<motion.pose.f
     <<','<<motion.foot<<','<<motion.state.height_m<<','<<movement_ack<<','<<reliable_ack<<',';
    write_motion_state(o,motion);o<<"]}";
}
// 公共角色只发可见状态和装备模板。物品实例与钱包只从当前会话读取。
inline std::string snapshot(Game& g,const Game::LocalView& view,int seat,int result,const InterestWorld& world,
                            const Interest& interest,size_t online,std::span<const nautilus_impact> impacts,bool include_map,uint64_t movement_ack){
    std::ostringstream o;
    o<<std::setprecision(11)<<"{\"self\":"<<view.self<<",\"seat\":"<<seat
     <<",\"ack\":"<<movement_ack<<",\"tick\":"<<view.tick<<",\"result\":"<<result<<",\"gold\":"<<view.inventory.state.gold
     <<",\"day\":"<<g.home_state().day_fraction<<",\"weather\":"<<g.planet_state().weather;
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
        const auto planet=g.planet_state();
        o<<",\"map\":{\"seed\":"<<planet.seed<<",\"planet_id\":"<<g.home_state().planet_id<<",\"style\":"<<planet.style<<",\"radius\":"<<g.snapshot_header().radius;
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
    o<<",\"preview_airborne\":"<<(view.action_preview.airborne?"true":"false");
    o<<",\"local_motion\":";write_motion_state(o,view.motion);
    o<<",\"actor_simulation\":"<<std::quoted(view.actor_simulation);
    const auto write_gate=[&](const auto& entry){
        const auto& gate=entry.gate;
        o<<'['<<entry.command<<','<<std::quoted(entry.clip)<<','<<entry.duration<<','<<entry.tags
         <<','<<gate.policy.required_tags<<','<<gate.policy.blocked_tags<<','<<static_cast<int>(gate.permitted)
         <<','<<static_cast<int>(gate.blocked)<<','<<gate.reject_tags<<','<<gate.occupied_tags<<','<<gate.cancel_action
         <<','<<entry.started_tags<<",[";
        bool first=true;
        for(const auto& window:entry.windows)if(window.mask){
            if(!first)o<<',';
            first=false;
            o<<'['<<window.mask<<','<<window.begin_s<<','<<window.end_s<<']';
        }
        o<<"],"<<entry.input_mask<<','<<entry.elapsed<<','<<entry.windup<<','<<entry.projectile
         <<','<<gate.stamina<<','<<gate.cost<<','<<entry.active<<','<<entry.contact<<']';
    };
    rows("action_gates",view.action_preview.commands,write_gate);
    rows("pose_gates",view.action_preview.poses,write_gate);
    o<<",\"pending_item\":"<<view.pending;
    rows("items",view.inventory.items,[&](auto& x){
        o<<'['<<x.id<<','<<std::quoted(x.definition_id)<<','<<std::quoted(x.name)<<','<<x.quantity<<','<<x.slot<<','<<x.target_slot<<','<<x.bag_index<<','<<x.slot_index<<']';
    });
    rows("switch_clips",view.switch_clips,[&](const auto& item){o<<'['<<item.first<<','<<std::quoted(item.second)<<']';});
    rows("actors",interest.updates,[&](auto id){
        const auto& x=world.actors[world.indices.at(id)];
        const auto& collider=world.colliders[world.indices.at(id)];
        o<<'['<<x.id<<','<<x.p<<','<<x.f<<','<<x.kind<<','<<x.mode<<','<<x.hp<<','<<x.max_health
         <<','<<collider.base<<','<<collider.radius<<','<<collider.height<<']';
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
    std::vector<nautilus_arrow> arrows(g.arrow_count());
    g.read_arrows(arrows);
    rows("arrows",arrows,[&](auto& x){o<<'['<<x.id<<','<<x.p<<','<<x.direction<<']';});
    o<<"}\n";
    return o.str();
}
}
