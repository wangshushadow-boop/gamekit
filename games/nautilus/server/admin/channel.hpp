#pragma once
#include "../live_rules.hpp"
#include "diagnostics.hpp"
#include <chrono>
#include <cerrno>
#include <optional>
#include <sstream>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace nautilus::lan {
// 管理工具与宿主同用户运行。抽象 Unix 套接字随进程关闭，没有端口或临时文件对外暴露。
// 每个连接只接收一次请求。网络读写不阻塞固定步，执行前由宿主收回场景写权限。
class AdminChannel {
    using Clock=std::chrono::steady_clock;
    int listener_=-1, peer_=-1;
    Clock::time_point deadline_;
    std::string input_,output_;
    size_t sent_=0;

    void reset(){
        if(peer_>=0)::close(peer_);
        peer_=-1;
        input_.clear();
        output_.clear();
        sent_=0;
    }
public:
    explicit AdminChannel(int port){
        sockaddr_un addr{};
        addr.sun_family=AF_UNIX;
        const auto name="nautilus-admin-"+std::to_string(geteuid())+"-"+std::to_string(port);
        name.copy(addr.sun_path+1,name.size());
        listener_=::socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
        if(listener_<0 || ::bind(listener_,reinterpret_cast<sockaddr*>(&addr),
                offsetof(sockaddr_un,sun_path)+1+name.size())<0 || ::listen(listener_,8)<0){
            if(listener_>=0)::close(listener_);
            throw std::runtime_error("无法创建本机配置管理通道");
        }
    }
    AdminChannel(const AdminChannel&)=delete;
    AdminChannel& operator=(const AdminChannel&)=delete;
    ~AdminChannel(){reset();::close(listener_);}

    bool poll(){
        if(peer_<0){
            peer_=::accept4(listener_,nullptr,nullptr,SOCK_CLOEXEC|SOCK_NONBLOCK);
            if(peer_<0)return false;
            ucred credentials{};
            socklen_t size=sizeof(credentials);
            if(getsockopt(peer_,SOL_SOCKET,SO_PEERCRED,&credentials,&size)<0 || credentials.uid!=geteuid()){
                reset();
                return false;
            }
            deadline_=Clock::now()+std::chrono::seconds(5);
        }
        if(Clock::now()>deadline_){reset();return false;}
        if(!output_.empty()){
            auto n=::send(peer_,output_.data()+sent_,output_.size()-sent_,MSG_NOSIGNAL);
            if(n>0)sent_+=n;
            if(sent_==output_.size() || (n<0&&errno!=EAGAIN&&errno!=EINTR))reset();
            return false;
        }
        char data[32768];
        for(;;){
            auto n=::recv(peer_,data,sizeof(data),0);
            if(n==0)return true;
            if(n<0){
                if(errno!=EAGAIN&&errno!=EINTR)reset();
                return false;
            }
            input_.append(data,n);
            if(input_.size()>98304+512){reset();return false;}
        }
    }

    template<class Debug>
    bool execute(LiveRules& rules,std::optional<Diagnostics>& stats,Debug debug){
        try{
            if(input_.starts_with("debug\n")){
                if(!stats)
                    throw std::invalid_argument("请用开发脚本启动调试世界");
                const auto reply=debug(input_.substr(6));
                output_="ok "+std::to_string(rules.revision)+"\n"+reply;
                return false;
            }
            if(input_=="snapshot"){
                output_="ok "+std::to_string(rules.revision)+"\n";
                rules.updates(0,[&](const auto& key,const auto& value){
                    output_+=key+" "+value+"\n";
                });
                return false;
            }
            auto newline=input_.find('\n');
            std::istringstream head(input_.substr(0,newline));
            std::string verb,key,extra;
            uint64_t expected=0;
            if(newline==std::string::npos || !(head>>verb>>expected>>key) || head>>extra ||
               (verb!="apply"&&verb!="validate") || key.find('#')!=std::string::npos)
                throw std::invalid_argument("无效的管理请求");
            if(expected!=rules.revision){
                output_="conflict 配置版本已改变，请重新读取";
                return false;
            }
            rules.apply(key,input_.substr(newline+1),verb=="validate");
            output_="ok "+std::to_string(rules.revision)+"\n";
            return verb=="apply";
        }catch(const std::exception& e){
            if(stats)stats->event("管理命令执行失败");
            output_=std::string("error ")+e.what();
            return false;
        }
    }
};
}
