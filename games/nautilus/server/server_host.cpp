#include "server_host.hpp"
#include "protocol.hpp"
#include "server_loop.hpp"
#include "instance_connections.hpp"
#include "live_rules.hpp"
#include "admin/channel.hpp"
#include "admin/runtime.hpp"
#include "world_store.hpp"
#include "nautilus/world_services.hpp"
#include <set>

namespace nautilus::lan {
using namespace std::chrono_literals;
volatile std::sig_atomic_t stopping = 0;
void request_stop(int) { stopping = 1; }

void serve_universe(GameHost& world, LiveRules& rules, const WorldStore& store,
                  const char* ip, int port) {
    RtcListener listener(ip,port);
    const auto codes = issue_tickets();
    std::optional<Diagnostics> stats;
    if(development_mode())stats.emplace().event("开发世界启动");
    std::vector<InstanceConnection> clients;
    std::map<uint64_t,Clock::time_point> checkpoints;
    std::set<uint64_t> unpublished;
    // 只消费已经交还写权限的场景。其他任务可在网络、存档和下一轮调度期间继续运行。
    auto harvest=[&](bool wait){
        const auto completed=world.collect_host(wait);
        if(stats&&world.idle())stats->collected();
        if(world.has_simulation_assets())store.commit_simulation_assets(world);
        store.ready(0); // 即使没有在线玩家也要传播写入异常。
        unpublished.insert(completed.begin(),completed.end());
        if(unpublished.empty())return;
        // 快场景可能总在慢场景之前发布。等各场景交还写权限后统一取菜单，
        // 由每个连接的下一帧带走。只缓存展示数据，执行时重新校验候选。
        if(world.idle())for(auto& c:clients){
            const auto& b=c.player.binding;
            if(!b.session)continue;
            const auto tick=world.instance_view(b.address.instance_id).tick();
            if(tick<c.next_operations_tick)continue;
            c.pending_menu=operations(world,b);
            for(auto& row:c.pending_menu)row.apply={};
            c.pending_sites.clear();
            if(world.directory().kind(b.address.instance_id)==SceneKind::surface){
                const auto planet=world.directory().mounts().at(b.address.instance_id).planet_id;
                // 仅公开建筑外观与地基位置，库存、工单与授权属于私人业务目录。
                for(const auto& site:world.services().buildings(planet))
                    c.pending_sites.push_back({site.id,site.kind,site.region_id,site.cells.front(),site.entrance});
            }
            c.next_operations_tick=tick+10;
        }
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
        if(!due.empty()){
            store.checkpoint_active(world,due);
            if(stats)stats->event("自动保存已排队，涉及 "+std::to_string(due.size())+" 个实例");
        }
    };
    AdminChannel admin(port);
    // 仅在 harvest(true) 后执行。调试迁移与玩家旅行共享同一套连接和帧序号规则。
    auto debug=[&](const std::string& input){
        const auto command=YAML::Load(input);
        const auto action=command["action"].as<std::string>();
        if(action=="monitor")return YAML::Dump(stats->snapshot(world.online_players().size(),
            clients.size(),world.directory().instances().size(),store.last_save_ms()));
        YAML::Node reply(YAML::NodeType::Map);
        if(action!="checkpoint")reply=debug_runtime(world,command);
        if(action=="inspect")return YAML::Dump(reply);
        if(action=="teleport"){
            for(auto& c:clients){
                if(!c.player.binding.session)continue;
                const auto before=c.player.epoch;
                c.player.rebind(world.online_players().at(c.player.binding.player_id));
                if(c.player.epoch!=before){
                    stats->event("玩家 "+std::to_string(c.player.binding.player_id)+" 传送到实例 "+
                        std::to_string(c.player.binding.address.instance_id));
                    c.deferred_command.clear();
                    c.reset_after_travel();
                }
            }
        }
        store.checkpoint(world);
        store.wait();
        if(action=="checkpoint")stats->event("世界存档已保存");
        else stats->event("调试命令 · "+reply["message"].as<std::string>());
        return YAML::Dump(reply);
    };
    // 团队航行或星球合并可能同时改变多个连接的绑定。旧作用域的输入只允许查原回执。
    auto refresh_binding=[&](InstanceConnection& c){
        if(!c.player.binding.session)return;
        const auto& next=world.online_players().at(c.player.binding.player_id);
        if(next==c.player.binding)return;
        const auto old_epoch=c.player.epoch;
        c.player.rebind(next);
        if(old_epoch==c.player.epoch)++c.player.epoch;
        c.reset_after_travel();
    };
    auto poll = [&] {
        const bool request=admin.poll();
        harvest(request||std::any_of(clients.begin(),clients.end(),[](auto& c){return !c.deferred_command.empty();}));
        if(auto socket=listener.accept()){
            if(clients.size()<64){
                auto& client=clients.emplace_back(std::move(socket));
                if(stats)client.rtc.tx_bytes=&stats->tx_bytes;
            }
            else socket->close();
        }
        // 两次 harvest 之间没有新场景任务。同轮的登出、登录和迁移在一个结构检查点原子落盘。
        std::set<uint64_t> checkpoint_scopes;
        if(request&&admin.execute(rules,stats,debug)){
            if(stats)stats->event("配置已发布，版本 "+std::to_string(rules.revision));
            checkpoint_scopes.insert(0);
        }
        std::erase_if(clients, [&](auto& c) {
            refresh_binding(c);
            if(c.player.binding.session&&world.instance_busy(c.player.binding.address.instance_id))return false;
            auto waiting_for_target=[&](const net::Command& cmd){
                if(cmd.operation()==net::Operation::D)return !world.idle();
                const auto target=c.player.travel_target(world,cmd);
                return target&&world.instance_busy(target->instance_id);
            };
            auto handle = [&](const net::Command* cmd,bool fast) {
                const auto source=c.player.binding.address.instance_id;
                const auto before=c.player.epoch;
                const bool joining=!c.player.binding.session;
                const auto ok=joining?c.player.join(world,c.rtc.ticket==codes[0],c.rtc.credential):c.player.receive(world,*cmd,fast);
                const bool global=ok&&!joining&&cmd->operation()==net::Operation::D&&c.player.asset_committed;
                if(global)refresh_binding(c);
                const auto target=c.player.binding.address.instance_id;
                if(stats){
                    const auto player=c.player.binding.player_id;
                    if(!ok)stats->event(joining?"登录被拒绝":"无效命令，已断开连接");
                    else if(joining)stats->event("玩家 "+std::to_string(player)+" 登录实例 "+std::to_string(target));
                    else if(c.player.epoch!=before)stats->event("玩家 "+std::to_string(player)+" 旅行 "+
                        std::to_string(source)+" → "+std::to_string(target));
                    else if(c.player.asset_committed)stats->event("玩家 "+std::to_string(player)+" 资产命令 "+
                        net::EnumNameOperation(cmd->operation())+"，结果码 "+std::to_string(c.player.result));
                }
                if(global){
                    c.next_operations_tick=0;
                    c.pending_menu.clear();
                    checkpoint_scopes.insert(0);
                }else if(ok&&joining&&c.player.binding.session){
                    checkpoint_scopes.insert(target);
                }else if(c.player.epoch!=before){
                    checkpoint_scopes.insert(source);
                    checkpoint_scopes.insert(target);
                }else if(c.player.asset_committed){
                    // 结构改变之后不能先入队依赖新身份或新地址的增量，随检查点一起提交并拦截相关发布。
                    if(checkpoint_scopes.empty())store.commit_asset(world,c.player.binding.player_id);
                    else checkpoint_scopes.insert(cmd->operation()==net::Operation::O?0:target);
                }else if(c.player.simulation_assets_committed){
                    if(checkpoint_scopes.empty())store.commit_simulation_assets(world);
                    else checkpoint_scopes.insert(target);
                }
                if(!global&&c.player.epoch!=before)c.reset_after_travel();
                return ok;
            };
            auto poll_peer=[&]{
                if(Clock::now()-c.last>10s){
                    if(stats)stats->event("连接超时");
                    return false;
                }
                try{
                    if(!c.rtc.negotiate(codes,ip))return false;
                }catch(const std::exception& error){
                    if(stats)stats->event("连接信令异常");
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
                        if(!bytes || bytes->size()>1024u)return false;
                        if(stats)stats->rx_bytes+=bytes->size();
                        const auto* packet=net::read({reinterpret_cast<const uint8_t*>(bytes->data()),bytes->size()});
                        if(const auto* ack=packet?packet->body_as_FrameAck():nullptr){
                            if(fast || !c.frames.acknowledge(ack->tick(),c.player.epoch))return false;
                            c.last=Clock::now();
                            continue;
                        }
                        const auto* cmd=packet?packet->body_as_Command():nullptr;
                        if(!cmd)return false;
                        if(!fast&&waiting_for_target(*cmd)){
                            c.travel_deadline=Clock::now()+2s;
                            c.deferred_command.assign(reinterpret_cast<const uint8_t*>(bytes->data()),
                                reinterpret_cast<const uint8_t*>(bytes->data())+bytes->size());
                            c.last=Clock::now();
                            return true;
                        }
                        if(!handle(cmd,fast))return false;
                        c.last=Clock::now();
                    }
                }
                if(!c.frames.pending().empty()){
                    try{c.rtc.frame(c.frames.pending());}
                    catch(const std::exception& error){
                        if(stats)stats->event("快照发送异常");
                        std::cerr<<"WebRTC 快照发送失败 "<<error.what()<<'\n';
                        return false;
                    }
                    c.frames.sent();
                }
                return true;
            };
            const bool keep=poll_peer();
            if(!keep&&c.player.binding.session&&world.disconnect_player(c.player.binding)){
                if(stats)stats->event("玩家 "+std::to_string(c.player.binding.player_id)+" 退出");
                checkpoint_scopes.insert(c.player.binding.address.instance_id);
            }
            if(!keep)c.rtc.signal->close();
            return !keep;
        });
        if(checkpoint_scopes.contains(0))for(auto& c:clients)refresh_binding(c);
        if(!checkpoint_scopes.empty())store.checkpoint(world,{checkpoint_scopes.begin(),checkpoint_scopes.end()});
    };
    run_loop(poll,[&](Clock::time_point now){
        if(stats)stats->scheduled(now);
        world.schedule_host();
    });
    world.collect_host(true);
    if(world.has_simulation_assets())store.commit_simulation_assets(world);
    store.checkpoint_active(world);store.wait();
}
}
