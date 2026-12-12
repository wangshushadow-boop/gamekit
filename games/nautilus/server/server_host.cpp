#include "server_host.hpp"
#include "protocol.hpp"
#include "server_loop.hpp"
#include "instance_connections.hpp"
#include "live_rules.hpp"
#include "world_store.hpp"
#include <set>

namespace nautilus::lan {
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void request_stop(int) { stopping = 1; }

void serve_universe(GameHost& world, LiveRules& rules, const WorldStore& store,
                  const char* ip, int port) {
    RtcListener listener(ip,port);
    const auto codes = issue_tickets();
    std::vector<InstanceConnection> clients;
    std::map<uint64_t,Clock::time_point> checkpoints;
    std::set<uint64_t> unpublished;
    // 只消费已经交还写权限的场景。其他任务可在网络、存档和下一轮调度期间继续运行。
    auto harvest=[&](bool wait){
        const auto completed=world.collect_host(wait);
        if(world.has_simulation_assets())store.commit_simulation_assets(world);
        store.ready(0); // 即使没有在线玩家也要传播写入异常。
        unpublished.insert(completed.begin(),completed.end());
        if(unpublished.empty())return;
        std::map<uint64_t,std::vector<InstanceConnection*>> groups;
        for(auto& c:clients){
            const auto id=c.player.binding.address.instance_id;
            if(c.player.binding.session&&unpublished.contains(id)&&!world.instance_busy(id))
                groups[id].push_back(&c);
        }
        // 同轮只判断一次提交状态，防止写线程恰在发布与清理之间完成，漏发快照。
        std::set<uint64_t> published;
        for(auto id:unpublished)if(!world.instance_busy(id)&&store.ready(id))published.insert(id);
        for(auto& [id,players]:groups){
            publish_instance(world,id,players,rules,published.contains(id));
        }
        for(auto id:published)unpublished.erase(id);
        // 逐场景轮转周期检查点，不能总在慢场景未完成时把它跳过。
        const auto now=Clock::now();
        std::vector<uint64_t> due;
        for(auto id:completed){
            auto [it,inserted]=checkpoints.try_emplace(id,now+3s);
            if(now>=it->second&&store.ready(id)){due.push_back(id);it->second=now+3s;}
        }
        if(!due.empty())store.checkpoint_active(world,due);
    };
    bool tuning_pending=false;
    auto poll = [&] {
        harvest(tuning_pending);
        tuning_pending=false;
        if(auto socket=listener.accept()){
            if(clients.size()<64)clients.emplace_back(std::move(socket));
            else socket->close();
        }
        // 两次 harvest 之间没有新场景任务。同轮的登出、登录和迁移在一个结构检查点原子落盘。
        std::set<uint64_t> checkpoint_scopes;
        std::erase_if(clients, [&](auto& c) {
            if(c.player.binding.session&&world.instance_busy(c.player.binding.address.instance_id))return false;
            auto waiting_for_target=[&](const net::Command& cmd){
                const auto target=c.player.travel_target(world,cmd);
                return target&&world.instance_busy(target->instance_id);
            };
            auto handle = [&](const net::Command* cmd,bool fast) {
                const auto source=c.player.binding.address.instance_id;
                const auto before=c.player.epoch;
                const auto tuning_before=c.player.tuning_ack;
                const bool joining=!c.player.binding.session;
                const auto ok=joining?c.player.join(world,c.rtc.ticket==codes[0],c.rtc.credential):c.player.receive(world,rules,*cmd,fast);
                const auto target=c.player.binding.address.instance_id;
                if(ok&&joining&&c.player.binding.session){
                    checkpoint_scopes.insert(target);
                }else if(c.player.epoch!=before){
                    checkpoint_scopes.insert(source);
                    checkpoint_scopes.insert(target);
                }else if(c.player.tuning_ack!=tuning_before&&c.player.tuning_reply&&c.player.tuning_error.empty()){
                    checkpoint_scopes.insert(0);
                }else if(c.player.asset_committed){
                    // 结构改变之后不能先入队依赖新身份或新地址的增量，随检查点一起提交并拦截相关发布。
                    if(checkpoint_scopes.empty())store.commit_asset(world,c.player.binding.player_id);
                    else checkpoint_scopes.insert(cmd->operation()==net::Operation::O?0:target);
                }else if(c.player.simulation_assets_committed){
                    if(checkpoint_scopes.empty())store.commit_simulation_assets(world);
                    else checkpoint_scopes.insert(target);
                }
                if(c.player.epoch!=before){
                    c.needs_map=true;c.interest={};c.pending_hits.clear();c.reset_action_feedback();c.rules_sent=0;
                    c.frames.travel();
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
                if(!c.player.binding.session){
                    if(PlayerSession::waiting_for_spawn(world,c.rtc.credential))return true;
                    if(!handle(nullptr,false))return false;
                }
                if(!c.deferred_command.empty()){
                    const auto* packet=net::read(c.deferred_command);
                    const auto* cmd=packet?packet->body_as_Command():nullptr;
                    if(!cmd)return false;
                    if(waiting_for_target(*cmd)){
                        if(Clock::now()<c.travel_deadline)return true;
                        // 仍按正常协议验证请求，繁忙的目标返回拒绝，源绑定保持有效。
                    }
                    if(!handle(cmd,false))return false;
                    c.deferred_command.clear();
                }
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
                            if(fast || !c.frames.acknowledge(ack->tick(),c.player.epoch))return false;
                            c.last=Clock::now();
                            continue;
                        }
                        const auto* cmd=packet?packet->body_as_Command():nullptr;
                        if(!cmd)return false;
                        // 管理员热更新在下一轮先收回场景并提交反馈，避免在遍历连接时丢帧。
                        const bool tune=!fast&&cmd->operation()==net::Operation::T&&c.player.owner&&!world.idle();
                        if(tune||(!fast&&waiting_for_target(*cmd))){
                            tuning_pending|=tune;
                            if(!tune)c.travel_deadline=Clock::now()+2s;
                            if(assembled.empty())c.deferred_command.assign(reinterpret_cast<const uint8_t*>(bytes->data()),
                                reinterpret_cast<const uint8_t*>(bytes->data())+bytes->size());
                            else c.deferred_command=std::move(assembled);
                            c.last=Clock::now();
                            return true;
                        }
                        if(!handle(cmd,fast))return false;
                        c.last=Clock::now();
                    }
                }
                if(!c.frames.pending().empty()){
                    try{c.rtc.frame(c.frames.pending());}
                    catch(const std::exception& error){std::cerr<<"WebRTC 快照发送失败 "<<error.what()<<'\n';return false;}
                    c.frames.sent();
                }
                return true;
            };
            const bool keep=poll_peer();
            if(!keep&&c.player.binding.session){
                world.disconnect_player(c.player.binding.player_id);
                checkpoint_scopes.insert(c.player.binding.address.instance_id);
            }
            if(!keep)c.rtc.signal->close();
            return !keep;
        });
        if(!checkpoint_scopes.empty())store.checkpoint(world,{checkpoint_scopes.begin(),checkpoint_scopes.end()});
    };
    run_loop(poll,[&](Clock::time_point){world.schedule_host();});
    world.collect_host(true);
    if(world.has_simulation_assets())store.commit_simulation_assets(world);
    store.checkpoint_active(world);store.wait();
}
}
