#include "planet_connections.hpp"
#include "live_rules.hpp"
#include "protocol.hpp"

namespace nautilus::lan {
static std::string scene_fields(const PlanetConnection& p){
    return "\"universe_id\":"+std::to_string(p.player.binding.address.universe_id)+",\"scene_id\":"+std::to_string(p.player.binding.address.scene_id)+
        ",\"epoch\":"+std::to_string(p.player.epoch)+",";
}

// 每个固定步采集一次，可靠帧降频或暂时阻塞不会直接吞掉中间步骤的反馈。
void collect_action_feedback(SurfaceScene& g,const std::vector<PlanetConnection*>& peers){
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
void send_frame(SurfaceScene& g,const std::vector<PlanetConnection*>& peers,Clock::time_point now,const LiveRules& live,const GameHost& universe){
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
        if(!p.wire.output.empty())continue;
        const auto view=g.player_view(p.player.binding.session,false).value();
        p.interest.select(world,self,view.tick,online);
        p.wire.sent=now;
        const bool include_map=p.needs_map||p.collision_revision!=g.physics_scene_revision();
        p.wire.output=snapshot(g,view,(p.player.owner ? 1 : 2),p.player.result,world,p.interest,online.size(),p.pending_hits,include_map,p.player.movement_ack,p.player.binding.session);
        p.wire.output.insert(1,"\"planet_id\":"+std::to_string(g.planet_id())+","+scene_fields(p));
        if(p.needs_map){
            std::ostringstream directory;
            directory<<"\"destinations\":[";
            bool first=true;
            for(const auto& entry:universe.planets(p.player.binding.address.universe_id)){
                if(!entry.scene_id)continue;
                if(!first)directory<<',';
                first=false;
                const auto& planet=entry.data;
                directory<<"{\"id\":"<<planet.planet_id<<",\"x\":"<<planet.x<<",\"y\":"<<planet.y
                         <<",\"z\":"<<planet.z<<",\"style\":"<<planet.style<<",\"seed\":"<<planet.seed<<'}';
            }
            directory<<"],";
            p.wire.output.insert(1,directory.str());
        }
        p.collision_revision=g.physics_scene_revision();
        const auto* receipt=universe.asset_receipt(p.player.binding.player_id);
        const auto player=p.player.binding.player_id;
        const auto& organizations=universe.organizations();const auto org=organizations.membership(player);
        p.wire.output.insert(1,"\"organization\":{\"id\":"+std::to_string(org)+
            ",\"rights\":"+std::to_string(organizations.permissions(org,player))+
            ",\"invite\":"+std::to_string(organizations.invitation(player))+"},"+
            "\"world_id\":\""+universe.world_identity()+"\",\"player_id\":"+std::to_string(player)+
            ",\"asset_reply_seq\":"+std::to_string(p.player.asset_reply_seq)+
            ",\"asset_reply_result\":"+std::to_string(p.player.asset_reply_result)+
            ",\"asset_seq\":"+std::to_string(receipt?receipt->serial:0)+
            ",\"asset_result\":"+std::to_string(receipt?receipt->result:0)+
            ",\"asset_tick\":"+std::to_string(receipt?receipt->tick:0)+
            ",\"reliable_ack\":"+std::to_string(p.player.reliable_seq)+",\"aim_ack\":"+std::to_string(p.player.aim_seq)+",\"rules_revision\":"+std::to_string(live.revision)+",");
        if(p.rules_sent!=live.revision||p.player.tuning_reply){
            std::ostringstream fields;
            const auto& cfg=g.movement_config();
            fields<<std::setprecision(11)<<"\"movement_config\":["<<cfg.sprint_speed<<','<<cfg.crouch_speed<<','<<cfg.player_radius_m<<"],"
                  <<"\"live_rules\":"<<live.updates(p.rules_sent)<<",\"tuning_ack\":"<<p.player.tuning_ack
                  <<",\"tuning_error\":"<<std::quoted(hex_text(p.player.tuning_error))<<',';
            p.wire.output.insert(1,fields.str());
            p.rules_sent=live.revision;
            p.player.tuning_reply=false;
        }
        // 输入 ACK 表示接收，权威动作结果是独立的准入/提交反馈。
        std::ostringstream feedback;
        feedback<<"\"action_results_dropped\":"<<p.feedback_dropped<<",\"action_results\":[";
        bool first_feedback=true;
        for(const auto& entry:p.pending_actions){
            const auto& a=entry.result;
            if(!first_feedback)feedback<<',';
            first_feedback=false;
            feedback<<'['<<entry.tick<<','<<entry.actor<<','<<a.command<<','<<a.decision<<','<<a.phase<<','<<a.target<<','<<a.serial<<']';
        }
        feedback<<"],";
        p.wire.output.insert(1,feedback.str());
        p.pending_actions.clear();p.feedback_dropped=0;
        p.pending_hits.clear();
        if(p.needs_map && p.player.epoch==1)p.wire.output.insert(1,"\"realtime\":\""+p.cookie+"\",");
        p.needs_map=false;
    }
}
// 两次世界快照之间只回传本人的脚底与朝向，避免重复编码整个星球。
void send_motion(SurfaceScene& g,const std::vector<PlanetConnection*>& peers,Clock::time_point now){
    for(auto* peer:peers){
        auto& p=*peer;
        if(p.needs_map||p.realtime(now)||!p.wire.output.empty())continue;
        const auto motion=g.player_motion(p.player.binding.session);
        if(!motion)continue;
        std::ostringstream o;
        write_motion_packet(o,g.tick(),*motion,p.player.movement_ack,p.player.reliable_seq);
        o<<'\n';
        p.wire.output=o.str();p.wire.output.insert(1,scene_fields(p));p.wire.sent=now;
    }
}
// UDP 只接受绑定凭证和连续移动，不执行攻击、交易或背包命令。
void read_datagrams(int fd,GameHost& world,std::vector<PlanetConnection>& peers){
    for(int i=0;i<128;++i){
        char buf[320];
        sockaddr_in from{};socklen_t size=sizeof(from);
        const auto n=recvfrom(fd,buf,sizeof(buf),0,reinterpret_cast<sockaddr*>(&from),&size);
        if(n<0)break;
        if(n<=33||n>=sizeof(buf)||buf[32]!=' ')continue;
        auto peer=std::find_if(peers.begin(),peers.end(),[&](auto& p){
            return p.player.binding.session&&p.cookie==std::string_view(buf,32);
        });
        if(peer==peers.end())continue;
        std::string cmd(buf+33,n-33);
        if(cmd=="?"){
            sendto(fd,"{}",2,0,reinterpret_cast<sockaddr*>(&from),size);
            continue;
        }
        std::istringstream envelope(cmd);
        uint64_t uni,id,epoch;
        if(!(envelope>>uni>>id>>epoch)||uni!=peer->player.binding.address.universe_id||id!=peer->player.binding.address.scene_id||epoch!=peer->player.epoch)continue;
        std::getline(envelope>>std::ws,cmd);
        if(peer->datagrams++<8&&peer->player.dispatch(world.surface_scene(id),cmd,true)){
            peer->datagram_address=from;
            peer->datagram_time=peer->wire.last=Clock::now();
        }
    }
}

void write_datagrams(int fd,SurfaceScene& g,const std::vector<PlanetConnection*>& peers,const InterestRules& rules){
    const auto now=Clock::now();
    if(std::none_of(peers.begin(),peers.end(),[&](auto* p){return p->player.binding.session&&p->realtime(now);}))return;
    const auto tick=g.tick();
    std::unordered_map<uint64_t,std::string> packets;
    for(auto* src:peers){
        auto& source=*src;
        if(!source.player.binding.session)continue;
        const auto motion=g.player_motion(source.player.binding.session);
        if(!motion)continue;
        std::ostringstream out;
        write_motion_packet(out,tick,*motion,source.player.movement_ack,source.player.reliable_seq);
        packets.emplace(motion->id,out.str());
    }
    for(auto* client:peers){
        auto& dest=*client;
        if(!dest.player.binding.session||!dest.realtime(now))continue;
        const auto self=g.player_motion(dest.player.binding.session)->id;
        auto send=[&](uint64_t id){
            const auto it=packets.find(id);
            if(it==packets.end())return;
            auto packet=it->second;
            packet.insert(1,scene_fields(dest));
            sendto(fd,packet.data(),packet.size(),0,reinterpret_cast<sockaddr*>(&dest.datagram_address),sizeof(sockaddr_in));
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
