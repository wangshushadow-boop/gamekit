#include "server_host.hpp"
#include "protocol.hpp"
#include "server_loop.hpp"
#include "planet_connections.hpp"
#include "live_rules.hpp"
#include "world_store.hpp"

namespace nautilus::lan {
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void request_stop(int) { stopping = 1; }

void serve_universe(GameHost& world, LiveRules& rules, const WorldStore& store,
                  const char* ip, int port) {
    RtcListener listener(ip,port);
    const auto codes = issue_tickets();
    std::vector<PlanetConnection> clients;
    auto checkpoint = Clock::now() + 3s;
    bool dirty = false, motion_only = false;

    auto poll = [&] {
        store.ready(); // 传播写入失败，即使当前没有客户端。
        if(auto socket=listener.accept()){
            if(clients.size()<64)clients.emplace_back(std::move(socket));
            else socket->close();
        }
        std::erase_if(clients, [&](auto& c) {
            auto handle = [&](const net::Command* cmd,bool fast) {
                const auto before=c.player.epoch;
                const auto tuning_before=c.player.tuning_ack;
                const bool joining=!c.player.binding.session;
                const auto ok=joining?c.player.join(world,c.rtc.ticket==codes[0],c.rtc.credential):c.player.receive(world,rules,*cmd,fast);
                // 权威资产结果或新身份发布之前必须完成持久化；失败直接停止宿主，
                // 避免向客户端确认内存中已经变化、磁盘却没有提交的状态。
                if((ok&&joining&&c.player.binding.session)||c.player.epoch!=before||(c.player.tuning_ack!=tuning_before&&c.player.tuning_reply&&c.player.tuning_error.empty())){
                    store.checkpoint(world);dirty=false;checkpoint=Clock::now()+3s;
                }else if(c.player.asset_committed){
                    store.commit_asset(world,c.player.binding.player_id);
                }else if(c.player.simulation_assets_committed){
                    store.commit_simulation_assets(world);
                }
                if(c.player.epoch!=before){
                    c.needs_map=true;c.interest={};c.pending_hits.clear();c.reset_action_feedback();c.rules_sent=0;
                    c.rtc.baseline_received=false;
                }
                return ok;
            };
            auto poll_peer=[&]{
                if(Clock::now()-c.last>10s)return false;
                try{
                    if(!c.rtc.negotiate(codes,ip))return false;
                }catch(const std::exception& error){
                    std::cerr<<"WebRTC 信令失败 "<<error.what()<<'\n';
                    return false;
                }
                if(!c.rtc.open())return !c.player.binding.session;
                if(!c.player.binding.session && !handle(nullptr,false))return false;
                for(auto channel:{c.rtc.control,c.rtc.motion}){
                    const bool fast=channel==c.rtc.motion;
                    for(unsigned i=0;i<32;++i){
                        const auto message=channel->receive();
                        if(!message)break;
                        const auto* bytes=std::get_if<rtc::binary>(&*message);
                        if(!bytes || bytes->size()>(c.player.owner&&!fast?200000u:1024u))return false;
                        const auto* packet=net::read({reinterpret_cast<const uint8_t*>(bytes->data()),bytes->size()});
                        std::vector<uint8_t> assembled;
                        if(const auto* part=packet?packet->body_as_Fragment():nullptr){
                            if(fast || !c.player.owner || part->total()>200000 || !part->total() ||
                               !part->bytes()->size() || part->bytes()->size()>8192 ||
                               part->offset()!=c.rtc.fragments.size() ||
                               part->bytes()->size()>part->total()-std::min(part->total(),part->offset()) ||
                               (c.rtc.fragment_total && c.rtc.fragment_total!=part->total()))return false;
                            c.rtc.fragment_total=part->total();
                            c.rtc.fragments.insert(c.rtc.fragments.end(),part->bytes()->begin(),part->bytes()->end());
                            if(c.rtc.fragments.size()<part->total())continue;
                            assembled.swap(c.rtc.fragments);
                            c.rtc.fragment_total=0;
                            packet=net::read(assembled);
                            if(!packet || !packet->body_as_Command())return false;
                        }
                        if(const auto* ack=packet?packet->body_as_FrameAck():nullptr){
                            if(fast || c.rtc.awaiting_frame!=ack->tick())return false;
                            c.rtc.awaiting_frame.reset();
                            c.rtc.baseline_received=true;
                            c.last=Clock::now();
                            continue;
                        }
                        const auto* cmd=packet?packet->body_as_Command():nullptr;
                        if(!cmd || !handle(cmd,fast))return false;
                        c.last=Clock::now();
                    }
                }
                if(!c.projection.empty()){
                    try{c.rtc.frame(c.projection);}
                    catch(const std::exception& error){std::cerr<<"WebRTC 快照发送失败 "<<error.what()<<'\n';return false;}
                    c.projection.clear();
                }
                return true;
            };
            const bool keep=poll_peer();
            if (c.player.binding.session) {
                dirty = true;
                if (!keep) {
                    world.disconnect_player(c.player.binding.player_id);
                    store.checkpoint(world);dirty=false;checkpoint=Clock::now()+3s;
                }
            }
            if(!keep)c.rtc.signal->close();
            return !keep;
        });

    };
    auto step = [&](Clock::time_point) {
        dirty=world.step_host()||dirty;
        // 只捕获本次资产日志涉及的角色、场景和事务。
        if(world.has_simulation_assets())store.commit_simulation_assets(world);
        const bool publish=store.ready();
        if(publish)motion_only=!motion_only;
        // 场景绑定与角色实例标识独立；AOI 仍按场景隔离。
        std::map<uint64_t,std::vector<PlanetConnection*>> groups;
        for(auto& c:clients){
            if(c.player.binding.session)groups[c.player.binding.address.scene_id].push_back(&c);
        }
        for(auto& [id,players]:groups){
            auto& game=world.surface_scene(id);
            collect_action_feedback(game,players);
            if(!publish)continue;
            send_positions(game,players,rules.interest);
            if(!motion_only)send_frame(game,players,rules,world);
        }
    };
    run_loop(poll, step, [&](Clock::time_point now) {
        if (!dirty || now < checkpoint) return;
        // 周期快照不与前一批写入堆叠；必要资产事务仍逐批排队。
        if(!store.ready())return;
        store.checkpoint_active(world);dirty=false;
        checkpoint = now + 3s;
    });
    store.checkpoint_active(world);store.wait();
}
}
