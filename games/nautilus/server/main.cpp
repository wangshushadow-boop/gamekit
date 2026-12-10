#include "poses.hpp"
#include "protocol.hpp"
#include "live_rules.hpp"
#include "jolt_platform.hpp"
#include "nautilus/universe.hpp"
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/random.h>
#include <unistd.h>
#include <chrono>
#include <charconv>
#include <iostream>
#include <thread>
#include <csignal>
#include <cstdlib>
#include <type_traits>
#include <fstream>
#include <functional>
#include <fcntl.h>
#include <sys/file.h>

namespace nautilus::lan {
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;

volatile std::sig_atomic_t stopping=0;
void stop(int){stopping=1;}

std::string ticket(){
    unsigned char bytes[16];
    if(getrandom(bytes,sizeof(bytes),0)!=sizeof(bytes))throw std::runtime_error("getrandom");
    std::ostringstream out;
    for(auto b:bytes)out<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(b);
    return out.str();
}

struct Peer {
    int fd=-1,seat=0,result=0;
    uint64_t session=0,movement_ack=0;
    std::string input,output;
    Clock::time_point last=Clock::now(),sent=last;
    unsigned requests=0,datagrams=0;
    bool needs_map=true;
    std::string cookie=ticket();
    sockaddr_in datagram_address{};
    uint64_t applied=0,reliable_seq=0,motion_seq=0,aim_seq=0;
    uint64_t rules_sent=0,tuning_ack=0;
    bool tuning_reply=false;
    std::string tuning_error;
    Clock::time_point datagram_time{};
    Interest interest;
    std::vector<nautilus_impact> pending_hits;

    bool realtime(Clock::time_point now)const{return now-datagram_time<500ms;}

    // 两条链路独立到达；业务序号按执行顺序生成，客户端移动确认仍使用输入序号。
    bool dispatch(Game& g,const std::string& line,bool datagram){
        std::istringstream in(line);
        std::string op,rest;
        int64_t seq;
        if(!(in>>op>>seq)||seq<=0)return false;
        std::getline(in,rest);
        const auto serial=static_cast<uint64_t>(seq);
        if(!datagram){
            if(serial<=reliable_seq){result=NAUTILUS_DENIED;return true;}
            reliable_seq=serial;
        }else if(op!="I"&&op!="A")return false;
        if(op=="I"){
            std::istringstream fields(rest);
            Vec3 move,face;
            int flags,action,target;
            if(!(fields>>move.x>>move.y>>move.z>>face.x>>face.y>>face.z>>flags>>action>>target)
               ||!(fields>>std::ws).eof())return false;
            if(datagram&&(action!=0||target!=0))return false;
            if(action==0&&serial<=motion_seq)return !datagram;
        }
        if(datagram&&op=="A"&&serial<=aim_seq)return false;
        uint64_t ack=0;
        if(!command(g,session,op+" "+std::to_string(++applied)+rest,result,&ack))return false;
        if(op=="A")aim_seq=std::max(aim_seq,serial);
        if(ack){movement_ack=std::max(movement_ack,serial);motion_seq=std::max(motion_seq,serial);}
        return true;
    }

    template<class World>
    bool receive(World& g,const std::array<std::string,2>& codes,LiveRules* rules){
        char buf[4096];
        auto n=recv(fd,buf,sizeof(buf),0);
        if(n<0)return errno==EAGAIN||errno==EINTR;
        if(!n)return false;
        input.append(buf,n);
        for(;;){
            auto pos=input.find('\n');
            const size_t limit=seat==1&&input.starts_with("T ")?197000:256;
            if(pos==std::string::npos)return input.size()<=limit;
            if(pos>limit||++requests>32)return false;
            auto line=input.substr(0,pos);
            input.erase(0,pos+1);
            if(!session){
                if constexpr(std::is_same_v<World,Game>){
                    // 同一世界共享加入码，每个访客的背包和存档按自己的角色编号恢复。
                    std::istringstream join(line);
                    std::string op,code,profile;
                    if(!(join>>op>>code>>profile)||op!="JOIN1"||!(join>>std::ws).eof()||profile.size()!=13)return false;
                    uint64_t id=0;
                    const auto end=profile.data()+profile.size();
                    const auto parsed=std::from_chars(profile.data(),end,id,16);
                    if(parsed.ec!=std::errc{}||parsed.ptr!=end||id<2)return false;
                    if(code==codes[0]){seat=1;id=g.owner_player_id();}
                    else if(code==codes[1]&&id!=g.owner_player_id())seat=2;
                    else return false;
                    session=g.join_player(id);
                }else{
                    for(int i=0;i<2;++i)if(line=="JOIN1 "+codes[i])seat=i+1;
                    if(seat)session=g.join_player(seat);
                }
                if(!session)return false;
            }else if constexpr(std::is_same_v<World,Game>){
                if(line.starts_with("T ")){
                    std::istringstream fields(line.substr(2));
                    int64_t seq;
                    if(!rules||!(fields>>seq)||seq<=0)return false;
                    tuning_ack=static_cast<uint64_t>(seq);
                    tuning_reply=true;
                    tuning_error.clear();
                    if(seat!=1)tuning_error="只有世界主人可以修改联机规则";
                    else if(tuning_ack<=reliable_seq)tuning_error="调参请求已过期";
                    else{
                        reliable_seq=tuning_ack;
                        try{rules->apply(fields);}
                        catch(const std::exception& e){tuning_error=e.what();}
                    }
                }else if(!dispatch(g,line,false))return false;
            }else if(!command(g,session,line,result))return false;
            last=Clock::now();
        }
    }
    bool flush(){
        if(output.empty())return true;
        if(Clock::now()-sent>5s)return false;
        auto n=send(fd,output.data(),output.size(),MSG_NOSIGNAL);
        if(n<0)return errno==EAGAIN||errno==EINTR;
        output.erase(0,n);
        return true;
    }
};

void send_frame(Game& g,std::vector<Peer>& peers,Clock::time_point now,const InterestRules& rules,const LiveRules& live){
    std::array<nautilus_impact,256> events;
    auto count=g.read_impacts(events);
    if(std::none_of(peers.begin(),peers.end(),[](const auto& p){return p.session!=0;}))return;
    InterestWorld world(g,rules);
    std::unordered_set<uint64_t> online;
    for(const auto& p:peers)if(p.session)online.insert(g.player_motion(p.session)->id);
    for(auto& p:peers){
        if(!p.session)continue;
        const auto self=g.player_motion(p.session)->id;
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
        if(!p.output.empty())continue;
        const auto view=g.player_view(p.session,false).value();
        p.interest.select(world,self,view.tick,online);
        p.sent=now;
        p.output=snapshot(g,view,p.seat,p.result,world,p.interest,online.size(),p.pending_hits,p.needs_map,p.movement_ack);
        p.output.insert(1,"\"reliable_ack\":"+std::to_string(p.reliable_seq)+",");
        if(p.rules_sent!=live.revision||p.tuning_reply){
            std::ostringstream fields;
            const auto& cfg=g.movement_config();
            fields<<std::setprecision(11)<<"\"movement_config\":["<<cfg.sprint_speed<<','<<cfg.crouch_speed<<','<<cfg.player_radius_m<<"],"
                  <<"\"action_config\":{\"roll_s\":"<<cfg.dodge_duration_s<<",\"step_s\":"<<cfg.step_dodge_duration_s
                  <<",\"roll_m\":"<<cfg.dodge_distance_m<<",\"step_m\":"<<cfg.step_dodge_distance_m
                  <<",\"jump_s\":"<<cfg.jump_hold_max_s<<",\"jump_min\":"<<cfg.jump_min_speed<<",\"jump_max\":"<<cfg.jump_speed
                  <<",\"gravity\":"<<cfg.gravity<<",\"switch_s\":"<<cfg.weapon_switch_s<<",\"charge_s\":"<<cfg.attack_charge_max_s
                  <<",\"prepare_s\":"<<cfg.attack_prepare_min_s<<",\"heavy_s\":"<<cfg.attack_hold_threshold_s<<",\"curve\":[";
            for(size_t i=0;i<cfg.dodge_curve.size();++i){if(i)fields<<',';fields<<cfg.dodge_curve[i];}
            fields<<"]},\"live_rules\":"<<live.updates(p.rules_sent)<<",\"tuning_ack\":"<<p.tuning_ack
                  <<",\"tuning_error\":"<<std::quoted(hex_text(p.tuning_error))<<',';
            p.output.insert(1,fields.str());
            p.rules_sent=live.revision;
            p.tuning_reply=false;
        }
        p.pending_hits.clear();
        if(p.needs_map)p.output.insert(1,"\"realtime\":\""+p.cookie+"\",");
        p.needs_map=false;
    }
}
// 两次世界快照之间只回传本人的脚底与朝向，避免重复编码整个星球。
void send_motion(Game& g,std::vector<Peer>& peers,Clock::time_point now){
    for(auto& p:peers)if(p.session&&!p.needs_map&&!p.realtime(now)&&p.output.empty()){
        const auto motion=g.player_motion(p.session);
        if(!motion)continue;
        std::ostringstream o;
        o<<std::setprecision(11)<<"{\"tick\":"<<g.snapshot_header().tick<<",\"motion\":["<<motion->id<<','<<motion->pose.p<<','<<motion->pose.f
         <<','<<motion->foot<<','<<motion->height<<','<<p.movement_ack<<','<<motion->vertical_speed<<','<<motion->support_offset<<','<<motion->air_jump_ready<<"]}\n";
        p.output=o.str();p.sent=now;
    }
}
void send_frame(JoltPlatform& scene,std::vector<Peer>& peers,Clock::time_point now){
    for(auto& p:peers)if(p.session&&p.output.empty()){
        p.sent=now;
        p.output=scene.snapshot(p.seat);
    }
}

// UDP 只接受绑定凭证和连续移动，不执行攻击、交易或背包命令。
void read_datagrams(int fd,Game& g,std::vector<Peer>& peers){
    for(int i=0;i<128;++i){
        char buf[320];
        sockaddr_in from{};socklen_t size=sizeof(from);
        const auto n=recvfrom(fd,buf,sizeof(buf),0,reinterpret_cast<sockaddr*>(&from),&size);
        if(n<0)break;
        if(n<=33||n>=sizeof(buf)||buf[32]!=' ')continue;
        auto peer=std::find_if(peers.begin(),peers.end(),[&](auto& p){
            return p.session&&p.cookie==std::string_view(buf,32);
        });
        if(peer==peers.end())continue;
        std::string cmd(buf+33,n-33);
        if(cmd=="?"){
            sendto(fd,"{}",2,0,reinterpret_cast<sockaddr*>(&from),size);
            continue;
        }
        if(peer->datagrams++<8&&peer->dispatch(g,cmd,true)){
            peer->datagram_address=from;
            peer->datagram_time=peer->last=Clock::now();
        }
    }
}

void write_datagrams(int fd,Game& g,std::vector<Peer>& peers,const InterestRules& rules){
    const auto now=Clock::now();
    if(std::none_of(peers.begin(),peers.end(),[&](auto& p){return p.session&&p.realtime(now);}))return;
    const auto tick=g.snapshot_header().tick;
    std::unordered_map<uint64_t,std::string> packets;
    for(auto& source:peers){
        if(!source.session)continue;
        const auto motion=g.player_motion(source.session);
        if(!motion)continue;
        std::ostringstream out;
        out<<std::setprecision(11)<<"{\"tick\":"<<tick<<",\"motion\":["<<motion->id<<','<<motion->pose.p
           <<','<<motion->pose.f<<','<<motion->foot<<','<<motion->height<<','<<source.movement_ack<<','<<motion->vertical_speed<<','<<motion->support_offset<<','<<motion->air_jump_ready<<"]}";
        packets.emplace(motion->id,out.str());
    }
    for(auto& dest:peers){
        if(!dest.session||!dest.realtime(now))continue;
        const auto self=g.player_motion(dest.session)->id;
        auto send=[&](uint64_t id){
            const auto it=packets.find(id);
            if(it!=packets.end())sendto(fd,it->second.data(),it->second.size(),0,reinterpret_cast<sockaddr*>(&dest.datagram_address),sizeof(sockaddr_in));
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

template<class World>
void serve(World& g,const char* ip,int port,const std::function<void()>& step,const std::function<void()>& save={},const InterestRules& rules={},LiveRules* live=nullptr){
    const int listener=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK,0),on=1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&on,sizeof(on));
    sockaddr_in address{};
    address.sin_family=AF_INET;
    address.sin_port=htons(port);
    if(port<1||port>65535||inet_pton(AF_INET,ip,&address.sin_addr)!=1||
       bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))||listen(listener,SOMAXCONN))
        throw std::runtime_error("无法监听指定 IPv4 地址和端口");

    int udp=-1;
    if constexpr(std::is_same_v<World,Game>){
        udp=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK,0);
        if(udp<0||bind(udp,reinterpret_cast<sockaddr*>(&address),sizeof(address)))throw std::runtime_error("无法监听移动数据报端口");
    }
    std::array<std::string,2> codes{ticket(),ticket()};
    std::cout<<"OWNER "<<codes[0]<<"\nGUEST "<<codes[1]<<std::endl;
    std::vector<Peer> peers;
    auto next=Clock::now();
    unsigned frame=0;
    bool dirty=false;
    auto checkpoint=next+3s;
    while(!stopping){
        const int fd=accept4(listener,nullptr,nullptr,SOCK_NONBLOCK);
        if(fd>=0){
            setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on));
            peers.emplace_back().fd=fd;
        }
        for(auto& p:peers){
            if(p.fd<0)continue;
            if(p.session)dirty=true;
            if(Clock::now()-p.last>10s||!p.receive(g,codes,live)||!p.flush()){
                if(p.session){g.leave_player(p.session);checkpoint=Clock::now();}
                close(p.fd);
                p=Peer{};
            }
        }
        if constexpr(std::is_same_v<World,Game>)read_datagrams(udp,g,peers);
        std::erase_if(peers,[](const Peer& p){return p.fd<0;});
        const auto now=Clock::now();
        if(!dirty)dirty=std::any_of(peers.begin(),peers.end(),[](const Peer& p){return p.session!=0;});
        if(now>=next){
            // 固定步长，挂起后最多补五步。慢连接只保留一个待发送快照。
            next=std::max(next,now-80ms)+20ms;
            step();
            if constexpr(std::is_same_v<World,Game>)write_datagrams(udp,g,peers,rules);
            frame=(frame+1)%(std::is_same_v<World,Game>?2:3);
            for(auto& p:peers){p.requests=0;p.datagrams=0;}
            if(!frame){
                if constexpr(std::is_same_v<World,Game>)send_frame(g,peers,now,rules,*live);
                else send_frame(g,peers,now);
            }
            else if constexpr(std::is_same_v<World,Game>)send_motion(g,peers,now);
        }
        if(save&&dirty&&now>=checkpoint){
            try{save();dirty=false;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
            checkpoint=now+3s;
        }
        std::this_thread::sleep_until(std::min(next,Clock::now()+3ms));
    }
    if(save&&dirty)save();
    if(udp>=0)close(udp);
    close(listener);
}
}

int main(int argc,char** argv){
    using namespace nautilus;
    try{
        std::signal(SIGTERM,lan::stop);
        std::signal(SIGINT,lan::stop);
        if(argc>=2&&std::string_view(argv[1])=="--jolt-platform"){
            if(argc!=4)throw std::runtime_error("nautilus_server --jolt-platform DATA PORT");
            auto cfg=load_config(std::filesystem::path(argv[2])/"world.yaml");
            lan::JoltPlatform scene(cfg.radius,cfg.gravity,cfg.jump_speed);
            lan::serve(scene,"127.0.0.1",std::stoi(argv[3]),[&]{scene.update(20);});
            return 0;
        }
        if(argc<3||argc>6)throw std::runtime_error("nautilus_server DATA POSES [IPv4 [PORT [SAVE]]]");
        lan::Poses poses(argv[2]);
        const std::filesystem::path path=argc==6?argv[5]:"nautilus-online.yaml";
        const auto lock=open((path.string()+".lock").c_str(),O_CREAT|O_RDWR,0600);
        if(lock<0||flock(lock,LOCK_EX|LOCK_NB)!=0)throw std::runtime_error("不能独占世界存档");
        const bool existing=std::filesystem::exists(path);
        std::unique_ptr<Universe> world;
        std::string config_header;
        if(existing){
            std::ifstream in(path,std::ios::binary);
            if(!in)throw std::runtime_error("无法读取世界存档");
            std::string data{std::istreambuf_iterator<char>(in),{}};
            if(data.starts_with("# nautilus-config ")){
                const auto newline=data.find('\n');
                if(newline==std::string::npos)throw std::runtime_error("存档配置头不完整");
                config_header=data.substr(0,newline+1);
            }
            world=Universe::restore(argv[1],std::string_view(data).substr(config_header.size()));
            world->resume_guests();
        }else world=std::make_unique<Universe>(argv[1],42,1,22,NAUTILUS_FOREST,true);
        if(world->enable_planet_physics()!=NAUTILUS_OK)throw std::runtime_error("星球碰撞初始化失败");
        auto& game=world->game();
        auto active_world=std::filesystem::path(argv[1])/"world.yaml";
        if(const char* rules=std::getenv("NAUTILUS_ACTIVE_RULES");rules&&*rules){
            active_world=rules;
            std::ifstream in(rules);
            if(!in)throw std::runtime_error("无法读取当前星球的运行参数");
            std::string yaml{std::istreambuf_iterator<char>(in),{}};
            game.apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }
        game.set_pose_sampler(lan::Poses::sample,&poses);
        game.validate_pose_sampler();
        if(!existing&&!game.equip_starter_main_hand())
            throw std::runtime_error("无法装备初始主手物品");
        game.leave_player(game.primary_session());
        lan::LiveRules live(*world,argv[1],active_world);
        lan::serve(game,argc>=4?argv[3]:"127.0.0.1",argc>=5?std::stoi(argv[4]):28777,
            [&]{world->update(20);},[&]{
                const auto data=world->save_shared();
                if(data.size()>8*1024*1024)throw std::runtime_error("世界进度超出可读取的存档大小");
                const auto tmp=path.string()+".server.tmp";
                std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
                out<<config_header<<data;
                out.close();
                if(!out)throw std::runtime_error("无法写入世界存档");
                std::filesystem::rename(tmp,path);
            },live.interest,&live);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
