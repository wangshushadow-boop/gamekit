#include "player_session.hpp"
#include "live_rules.hpp"
#include "protocol.hpp"
#include <charconv>

namespace nautilus::lan {
bool PlayerSession::bind(Game& game) {
    applied = 0;
    session = game.join_player(player_id);
    return session != 0;
}

void PlayerSession::leave(Game& game) {
    if (session) game.leave_player(session);
    session = 0;
}

// 两条链路独立到达；业务序号按执行顺序生成，客户端移动确认仍使用输入序号。
bool PlayerSession::dispatch(Game& g,const std::string& line,bool datagram){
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
    if(op=="A"&&serial<=aim_seq)return !datagram;
    uint64_t ack=0;
    if(!command(g,session,op+" "+std::to_string(++applied)+rest,result,&ack,
                (op!="I"&&op!="X")||serial>motion_seq))return false;
    if(op=="A")aim_seq=std::max(aim_seq,serial);
    if(ack){movement_ack=std::max(movement_ack,serial);motion_seq=std::max(motion_seq,serial);}
    return true;
}


bool PlayerSession::receive(Universe& world, const std::array<std::string, 2>& codes,
                            LiveRules& rules, const std::string& line) {
    auto& g = world.game();
    if (!session) {
        std::istringstream join(line);
        std::string op,code,profile;
        if(!(join>>op>>code>>profile)||op!="JOIN1"||!(join>>std::ws).eof()||profile.size()!=13)return false;
        uint64_t id=0;
        const auto end=profile.data()+profile.size();
        const auto parsed=std::from_chars(profile.data(),end,id,16);
        if(parsed.ec!=std::errc{}||parsed.ptr!=end||id<2)return false;
        if(code==codes[0]){owner=true;id=g.owner_player_id();}
        else if(code!=codes[1]||id==g.owner_player_id())return false;
        player_id=id;
        return bind(g);
    }
    if(line.starts_with("T ")){
        std::istringstream fields(line.substr(2));
        int64_t seq;
        if(!(fields>>seq)||seq<=0)return false;
        tuning_ack=static_cast<uint64_t>(seq);
        tuning_reply=true;
        tuning_error.clear();
        if(!owner)tuning_error="只有世界主人可以修改联机规则";
        else if(tuning_ack<=reliable_seq)tuning_error="调参请求已过期";
        else{
            reliable_seq=tuning_ack;
            try{rules.apply(fields);}
            catch(const std::exception& e){tuning_error=e.what();}
        }
    }else if(!dispatch(g,line,false))return false;
    return true;
}
}
