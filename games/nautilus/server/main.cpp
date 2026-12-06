#include "poses.hpp"
#include "protocol.hpp"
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
    unsigned requests=0;
    bool needs_map=true;

    template<class World>
    bool receive(World& g,const std::array<std::string,2>& codes){
        char buf[4096];
        auto n=recv(fd,buf,sizeof(buf),0);
        if(n<0)return errno==EAGAIN||errno==EINTR;
        if(!n)return false;
        input.append(buf,n);
        for(;;){
            auto pos=input.find('\n');
            if(pos==std::string::npos)return input.size()<=256;
            if(pos>256||++requests>32)return false;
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
                if(!command(g,session,line,result,&movement_ack))return false;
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

void send_frame(Game& g,std::vector<Peer>& peers,Clock::time_point now){
    std::array<nautilus_impact,256> events;
    auto count=g.read_impacts(events);
    std::vector<uint64_t> players;
    for(const auto& p:peers)if(p.session)players.push_back(g.player_motion(p.session)->id);
    for(auto& p:peers)if(p.session&&p.output.empty()){
        p.sent=now;
        p.output=snapshot(g,p.session,p.seat,p.result,players,{events.data(),count},p.needs_map,p.movement_ack);
        p.needs_map=false;
    }
}
// 两次世界快照之间只回传本人的脚底与朝向，避免重复编码整个星球。
void send_motion(Game& g,std::vector<Peer>& peers,Clock::time_point now){
    for(auto& p:peers)if(p.session&&!p.needs_map&&p.output.empty()){
        const auto motion=g.player_motion(p.session);
        if(!motion)continue;
        std::ostringstream o;
        o<<std::setprecision(11)<<"{\"motion\":["<<motion->id<<','<<motion->pose.p<<','<<motion->pose.f
         <<','<<motion->foot<<','<<motion->height<<','<<p.movement_ack<<"]}\n";
        p.output=o.str();p.sent=now;
    }
}
void send_frame(JoltPlatform& scene,std::vector<Peer>& peers,Clock::time_point now){
    for(auto& p:peers)if(p.session&&p.output.empty()){
        p.sent=now;
        p.output=scene.snapshot(p.seat);
    }
}

template<class World>
void serve(World& g,const char* ip,int port,const std::function<void()>& step,const std::function<void()>& save={}){
    const int listener=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK,0),on=1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&on,sizeof(on));
    sockaddr_in address{};
    address.sin_family=AF_INET;
    address.sin_port=htons(port);
    if(port<1||port>65535||inet_pton(AF_INET,ip,&address.sin_addr)!=1||
       bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))||listen(listener,SOMAXCONN))
        throw std::runtime_error("无法监听指定 IPv4 地址和端口");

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
            if(Clock::now()-p.last>10s||!p.receive(g,codes)||!p.flush()){
                if(p.session){g.leave_player(p.session);checkpoint=Clock::now();}
                close(p.fd);
                p=Peer{};
            }
        }
        std::erase_if(peers,[](const Peer& p){return p.fd<0;});
        const auto now=Clock::now();
        if(!dirty)dirty=std::any_of(peers.begin(),peers.end(),[](const Peer& p){return p.session!=0;});
        if(now>=next){
            // 固定步长，挂起后最多补五步。慢连接只保留一个待发送快照。
            next=std::max(next,now-80ms)+20ms;
            step();
            frame=(frame+1)%3;
            for(auto& p:peers)p.requests=0;
            if(!frame)send_frame(g,peers,now);
            else if constexpr(std::is_same_v<World,Game>)send_motion(g,peers,now);
        }
        if(save&&dirty&&now>=checkpoint){
            try{save();dirty=false;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
            checkpoint=now+3s;
        }
        std::this_thread::sleep_until(std::min(next,Clock::now()+3ms));
    }
    if(save&&dirty)save();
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
        if(const char* rules=std::getenv("NAUTILUS_ACTIVE_RULES");rules&&*rules){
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
            });
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
