#include "poses.hpp"
#include "protocol.hpp"
#ifdef NAUTILUS_JOLT_PLATFORM
#include "jolt_platform.hpp"
#endif
#include "nautilus/universe.hpp"
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/random.h>
#include <unistd.h>
#include <chrono>
#include <iostream>
#include <thread>

namespace nautilus::lan {
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;

std::string ticket(){
    unsigned char bytes[16];
    if(getrandom(bytes,sizeof(bytes),0)!=sizeof(bytes))throw std::runtime_error("getrandom");
    std::ostringstream out;
    for(auto b:bytes)out<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(b);
    return out.str();
}

struct Peer {
    int fd=-1,seat=0,result=0;
    uint64_t session=0;
    std::string input,output;
    Clock::time_point last=Clock::now(),sent=last;
    unsigned requests=0;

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
                for(int i=0;i<2;++i)if(line=="JOIN1 "+codes[i])seat=i+1;
                if(!seat||!(session=g.join_player(seat)))return false;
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

void send_frame(Game& g,std::array<Peer,8>& peers,Clock::time_point now){
    std::array<nautilus_impact,256> events;
    auto count=g.read_impacts(events);
    for(auto& p:peers)if(p.session&&p.output.empty()){
        p.sent=now;
        uint64_t teammate=0;
        for(const auto& other:peers)
            if(other.session&&other.seat!=p.seat)teammate=g.player_view(other.session)->self;
        p.output=snapshot(g,p.session,p.seat,p.result,teammate,{events.data(),count});
    }
}
#ifdef NAUTILUS_JOLT_PLATFORM
void send_frame(JoltPlatform& scene,std::array<Peer,8>& peers,Clock::time_point now){
    for(auto& p:peers)if(p.session&&p.output.empty()){
        p.sent=now;
        p.output=scene.snapshot(p.seat);
    }
}
#endif

template<class World>
void serve(World& g,const char* ip,int port){
    const int listener=socket(AF_INET,SOCK_STREAM|SOCK_NONBLOCK,0),on=1;
    setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&on,sizeof(on));
    sockaddr_in address{};
    address.sin_family=AF_INET;
    address.sin_port=htons(port);
    if(port<1||port>65535||inet_pton(AF_INET,ip,&address.sin_addr)!=1||
       bind(listener,reinterpret_cast<sockaddr*>(&address),sizeof(address))||listen(listener,8))
        throw std::runtime_error("无法监听指定 IPv4 地址和端口");

    std::array<std::string,2> codes{ticket(),ticket()};
    std::cout<<"OWNER "<<codes[0]<<"\nGUEST "<<codes[1]<<std::endl;
    std::array<Peer,8> peers;
    auto next=Clock::now();
    unsigned frame=0;
    for(;;){
        const int fd=accept4(listener,nullptr,nullptr,SOCK_NONBLOCK);
        if(fd>=0){
            auto free=std::find_if(peers.begin(),peers.end(),[](const auto& p){return p.fd<0;});
            if(free==peers.end())close(fd);
            else{
                setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on));
                free->fd=fd;
                free->last=Clock::now();
            }
        }
        for(auto& p:peers){
            if(p.fd<0)continue;
            if(Clock::now()-p.last>10s||!p.receive(g,codes)||!p.flush()){
                if(p.session)g.leave_player(p.session);
                close(p.fd);
                p=Peer{};
            }
        }
        const auto now=Clock::now();
        if(now>=next){
            // 固定步长，挂起后最多补五步。慢连接只保留一个待发送快照。
            next=std::max(next,now-80ms)+20ms;
            g.update(20);
            frame=(frame+1)%3;
            for(auto& p:peers)p.requests=0;
            if(!frame)send_frame(g,peers,now);
        }
        std::this_thread::sleep_until(std::min(next,Clock::now()+3ms));
    }
}
}

int main(int argc,char** argv){
    using namespace nautilus;
    try{
#ifdef NAUTILUS_JOLT_PLATFORM
        if(argc>=2&&std::string_view(argv[1])=="--jolt-platform"){
            if(argc!=4)throw std::runtime_error("nautilus_server --jolt-platform DATA PORT");
            auto cfg=load_config(std::filesystem::path(argv[2])/"world.yaml");
            lan::JoltPlatform scene(cfg.radius,cfg.gravity,cfg.jump_speed);
            lan::serve(scene,"127.0.0.1",std::stoi(argv[3]));
            return 0;
        }
#endif
        if(argc<3||argc>5)throw std::runtime_error("nautilus_server DATA POSES [IPv4 [PORT]]");
        lan::Poses poses(argv[2]);
        Universe world(argv[1],42,1,22,NAUTILUS_FOREST,true);
        auto& game=world.game();
        game.set_pose_sampler(lan::Poses::sample,&poses);
        game.validate_pose_sampler();
        const auto starter=load_config(std::filesystem::path(argv[1])/"world.yaml").starter_main_hand;
        for(auto item:game.player_inventory().items)
            if(item.definition_id==starter&&item.slot<0){game.equip_item(item.id);break;}
        game.leave_player(game.primary_session());
        lan::serve(game,argc>=4?argv[3]:"127.0.0.1",argc==5?std::stoi(argv[4]):28777);
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
