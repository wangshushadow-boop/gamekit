#include "instance_connections.hpp"
#include "live_rules.hpp"
#include "protocol.hpp"

namespace nautilus::lan {
namespace {
void write_session(Projection& out,const InstanceConnection& p,const GameHost& universe){
    const auto address=p.player.binding.address;
    out.field("planet_id",universe.directory().mounts().at(address.instance_id).planet_id);out.field("universe_id",address.universe_id);out.field("instance_id",address.instance_id);
    out.field("scene_id",universe.directory().instances().at(address.instance_id).scene_id);out.field("epoch",p.player.epoch);
    out.field("scene_kind",universe.directory().kind(address.instance_id));
    out.field("reliable_ack",p.player.reliable_seq);
    if(p.needs_map){
        out.list("asset_commands",asset_commands);
        out.list("world_asset_actions",world_asset_actions);
    }
    if(p.needs_map)out.array("routes",[&]{
        for(const auto& [id,m]:universe.directory().mounts()){
            if(m.universe_id!=address.universe_id||!universe.directory().selectable({m.universe_id,id}))continue;
            out.map([&]{
                out.field("instance_id",id);
                out.field("scene_id",universe.directory().instances().at(id).scene_id);
                out.field("scene_kind",universe.directory().kind(id));
                out.field("planet_id",m.planet_id);
            });
        }
    });
    if(p.needs_map)out.array("destinations",[&]{
        for(const auto& entry:universe.planets(address.universe_id)){
            if(!entry.accessible)continue;
            const auto& planet=entry.data;
            out.map([&]{
                out.field("id",planet.planet_id);out.field("x",planet.x);out.field("y",planet.y);out.field("z",planet.z);
                out.field("style",planet.style);out.field("seed",planet.seed);
            });
        }
    });
    const auto player=p.player.binding.player_id;
    const auto& organizations=universe.organizations();
    out.map("organization",[&]{
        const auto* member=organizations.membership(player);
        const auto* invite=organizations.invitation(player);
        out.field("id",member?member->organization:0);
        out.field("rights",member?asset_rights(member->role):0);
        out.field("invite",invite?invite->organization:0);
    });
    const auto* receipt=universe.asset_receipt(player);
    out.field("world_id",universe.world_identity());out.field("player_id",player);
    const auto& reply=p.player.asset_reply;
    out.field("asset_reply_serial",reply.serial);out.field("asset_reply_command",reply.command);out.field("asset_reply_result",reply.result);
    out.field("asset_seq",receipt?receipt->serial:0);out.field("asset_result",receipt?receipt->result:0);out.field("asset_tick",receipt?receipt->tick:0);
}

// 非球面空间共享一套局部坐标投影，角色编号、位置和确认序号都来自本实例已执行的固定步。
void send_cartesian(const GameHost& world,const SceneRuntime& scene,const std::vector<InstanceConnection*>& peers,const InterestRules& rules){
    struct Row {uint64_t id; CartesianPose pose;};
    std::unordered_map<EntityId,CartesianPose> online;
    for(const auto* peer:peers){
        const auto id=peer->player.binding.character_id;
        online.emplace(world.character_entity(id),std::get<CartesianPose>(world.character_location(id).value().placement));
    }
    for(auto* peer:peers){
        auto& p=*peer;
        if(p.frames.busy())continue;
        const auto self=world.character_entity(p.player.binding.character_id);
        const auto center=online.at(self).position;
        std::vector<Row> rows;
        std::unordered_map<EntityId,Subscription> members;
        for(const auto& hit:scene.cells().within(center,rules.leave_m,layer(Layer::actor))){
            const auto it=online.find(hit.id);
            if(it==online.end())continue;
            const auto delta=sub(center,hit.position);
            if(!p.interest.members.contains(hit.id)&&dot(delta,delta)>rules.enter_m*rules.enter_m)continue;
            rows.push_back({hit.id,it->second});
            members.try_emplace(hit.id);
        }
        p.interest.members.swap(members);
        Projection out;
        out.map([&]{
            write_session(out,p,world);
            out.field("self",self);
            out.field("seat",p.player.owner?1:2);
            out.field("tick",scene.tick());
            out.field("ack",scene.movement_ack(p.player.binding.session));
            out.field("result",p.player.result);
            out.field("online_count",online.size());
            out.rows("players",rows,[&](const auto& row){out.value(row.id);});
            out.rows("residents",rows,[&](const auto& row){out.row(row.id,row.pose.position,row.pose.forward);});
        });
        p.frames.prepare(scene.tick(),p.player.epoch,out.finish());
        p.needs_map=false;
    }
}

// 每个固定步采集一次，可靠帧降频或暂时阻塞不会直接吞掉中间步骤的反馈。
void collect_action_feedback(SurfaceScene& g,const std::vector<InstanceConnection*>& peers){
    for(auto* peer:peers){
        auto& p=*peer;
        const auto actor=g.player_motion(p.player.binding.session);
        if(!actor){p.reset_action_feedback();continue;}
        if(p.feedback_actor!=actor->id)p.reset_action_feedback();
        if(p.feedback_actor==actor->id&&p.feedback_tick==g.tick())continue;
        p.feedback_actor=actor->id;p.feedback_tick=g.tick();
        for(const auto& row:g.action_results(p.player.binding.session)){
            if(p.pending_actions.size()>=256){
                p.pending_actions.erase(p.pending_actions.begin());
                if(p.feedback_dropped<UINT32_MAX)++p.feedback_dropped;
            }
            p.pending_actions.push_back({g.tick(),actor->id,row});
        }
    }
}
void send_frame(SurfaceScene& g,const std::vector<InstanceConnection*>& peers,const LiveRules& live,const GameHost& universe){
    const auto& rules=live.interest;
    std::array<nautilus_impact,256> events;
    auto count=g.read_impacts(events);
    if(std::none_of(peers.begin(),peers.end(),[](auto* p){return p->player.binding.session!=0;}))return;
    InterestWorld world(g,rules);
    std::unordered_set<uint64_t> online;
    for(auto* p:peers)online.insert(g.player_motion(p->player.binding.session)->id);
    for(auto* peer:peers){
        auto& p=*peer;
        if(!p.player.binding.session)continue;
        const auto self=g.player_motion(p.player.binding.session)->id;
        for(size_t i=0;i<count;++i){
            const auto& hit=events[i];
            const bool personal=hit.attacker_id==self||hit.target_id==self;
            if(personal)p.interest.fighting_until[hit.attacker_id==self?hit.target_id:hit.attacker_id]=hit.tick+rules.combat_hold_ticks;
            if(personal||p.interest.members.contains(hit.attacker_id)||p.interest.members.contains(hit.target_id)){
                if(p.pending_hits.size()<256)p.pending_hits.push_back(hit);
                else if(personal){
                    auto other=std::find_if(p.pending_hits.begin(),p.pending_hits.end(),[&](auto& h){return h.attacker_id!=self&&h.target_id!=self;});
                    if(other!=p.pending_hits.end())*other=hit;
                }
            }
        }
        if(p.frames.busy())continue;
        const auto view=g.player_view(p.player.binding.session,false).value();
        p.interest.select(world,self,view.tick,online);
        const bool include_map=p.needs_map||p.collision_revision!=g.physics_scene_revision();
        Projection out;
        out.map([&]{
            snapshot(out,g,view,p.player.owner?1:2,p.player.result,world,p.interest,online.size(),p.pending_hits,include_map,g.movement_ack(p.player.binding.session),p.player.binding.session);
            write_session(out,p,universe);
            const auto aim=g.aim_receipt(p.player.binding.session);
            out.field("aim_ack",aim.accepted);out.field("aim_rejected",aim.rejected);out.field("aim_error",aim.error);
            out.field("rules_revision",live.revision);
            if(p.rules_sent!=live.revision||p.player.tuning_reply){
                const auto& cfg=g.movement_config();
                out.array("movement_config",[&]{out.value(cfg.sprint_speed);out.value(cfg.crouch_speed);out.value(cfg.player_radius_m);});
                out.map("live_rules",[&]{live.updates(p.rules_sent,[&](auto& name,auto& hex){out.field(name.c_str(),hex);});});
                out.field("tuning_ack",p.player.tuning_ack);out.field("tuning_error",hex_text(p.player.tuning_error));
                p.rules_sent=live.revision;p.player.tuning_reply=false;
            }
            out.field("action_results_dropped",p.feedback_dropped);
            out.rows("action_results",p.pending_actions,[&](const auto& entry){
                const auto& a=entry.result;out.row(entry.tick,entry.actor,a.command,a.decision,a.phase,a.target,a.serial);
            });
        });
        p.frames.prepare(view.tick,p.player.epoch,out.finish());
        p.collision_revision=g.physics_scene_revision();
        p.pending_actions.clear();p.feedback_dropped=0;
        p.pending_hits.clear();
        p.needs_map=false;
    }
}
void send_positions(SurfaceScene& g,const std::vector<InstanceConnection*>& peers,const InterestRules& rules){
    const auto tick=g.tick();
    if(tick%2)return;
    struct Sample {SurfaceScene::LocalMotion motion; uint64_t ack,reliable;};
    std::unordered_map<uint64_t,Sample> packets;
    for(auto* source:peers){
        if(auto motion=g.player_motion(source->player.binding.session))
            packets.emplace(motion->id,Sample{*motion,g.movement_ack(source->player.binding.session),source->player.reliable_seq});
    }
    for(auto* client:peers){
        auto& dest=*client;
        if(!dest.rtc.open())continue;
        const auto self=g.player_motion(dest.player.binding.session)->id;
        auto send=[&](uint64_t id){
            const auto it=packets.find(id);
            if(it==packets.end())return;
            const auto& sample=it->second;
            if(!dest.frames.baseline_received() || dest.rtc.motion->bufferedAmount()>2048)return;
            const auto& m=sample.motion;
            const auto vec=[](auto v){return net::Vector3d(v.x,v.y,v.z);};
            const auto pos=vec(m.pose.p),face=vec(m.pose.f),foot=vec(m.foot);
            const auto address=dest.player.binding.address;
            const net::Scope scope(address.universe_id,address.instance_id,dest.player.epoch);
            flatbuffers::FlatBufferBuilder b;
            net::finish(b,net::Payload::Motion,net::CreateMotion(b,&scope,tick,id,&pos,&face,&foot,m.state.height_m,sample.ack,sample.reliable).Union());
            if(dest.rtc.motion->isOpen()){
                try {dest.rtc.motion->send(reinterpret_cast<const std::byte*>(b.GetBufferPointer()),b.GetSize());}
                catch(const std::exception&){dest.rtc.signal->close();}
            }
        };
        send(self);
        std::vector<uint64_t> due;
        for(auto id:dest.interest.players){
            const auto& sub=dest.interest.members.at(id);
            if(id!=self&&tick>=sub.motion_sent+sub.period)due.push_back(id);
        }
        auto deadline=[&](uint64_t id){
            const auto& sub=dest.interest.members.at(id);
            const auto due_tick=sub.motion_sent+sub.period;
            const uint64_t bonus=sub.fighting?rules.far_ticks:0;
            return std::tuple{due_tick-std::min(due_tick,bonus),!sub.fighting,sub.period,id};
        };
        std::sort(due.begin(),due.end(),[&](auto a,auto b){return deadline(a)<deadline(b);});
        for(size_t i=0;i<std::min<size_t>(rules.motion_rows,due.size());++i){
            send(due[i]);
            dest.interest.members.at(due[i]).motion_sent=tick;
        }
    }
}

}

void publish_instance(GameHost& world,uint64_t id,const std::vector<InstanceConnection*>& peers,const LiveRules& rules,bool ready){
    const auto& scene=world.instance_view(id);
    const bool due=scene.tick()%2==0||std::any_of(peers.begin(),peers.end(),[](auto* p){return p->needs_map;});
    if(scene.kind()!=SceneKind::surface){
        if(ready&&due)send_cartesian(world,scene,peers,rules.interest);
        return;
    }
    auto& surface=world.surface_scene(id);
    collect_action_feedback(surface,peers);
    if(!ready)return;
    send_positions(surface,peers,rules.interest);
    if(due)send_frame(surface,peers,rules,world);
}
}
