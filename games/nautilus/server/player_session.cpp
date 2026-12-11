#include "player_session.hpp"
#include "live_rules.hpp"
#include "protocol.hpp"
#include <openssl/sha.h>
#include <array>

namespace nautilus::lan {
namespace {
// 角色名只用于本地档案选择；网络身份使用独立 256 位随机凭证，存档只保存摘要。
std::string credential_digest(std::string_view token){
    if(token.size()!=64||token.find_first_not_of("0123456789abcdef")!=std::string_view::npos)return {};
    std::array<unsigned char,SHA256_DIGEST_LENGTH> hash{};
    if(!SHA256(reinterpret_cast<const unsigned char*>(token.data()),token.size(),hash.data()))return {};
    constexpr char hex[]="0123456789abcdef";std::string result;result.reserve(64);
    for(auto b:hash){result.push_back(hex[b>>4]);result.push_back(hex[b&15]);}return result;
}
}
// 两条链路独立到达；业务序号按执行顺序生成，客户端移动确认仍使用输入序号。
bool PlayerSession::dispatch(SurfaceScene& g,const std::string& line,bool datagram){
    std::istringstream in(line);
    std::string op,rest;
    int64_t seq;
    if(!(in>>op>>seq)||seq<=0)return false;
    std::getline(in,rest);
    const auto serial=static_cast<uint64_t>(seq);
    // 资产变更只允许通过持久请求信封执行；移动、瞄准及动作输入保留原链路。
    if(asset_command(op))return false;
    if(!datagram){
        if(serial<=reliable_seq){result=NAUTILUS_DENIED;return true;}
        reliable_seq=serial;
    }else if(op!="I"&&op!="A")return false;
    if(op=="I"){
        std::istringstream fields(rest);
        Vec3 move,face;
        int flags,action;
        uint64_t target;
        if(!(fields>>move.x>>move.y>>move.z>>face.x>>face.y>>face.z>>flags>>action>>target)
           ||!(fields>>std::ws).eof())return false;
        if(datagram&&(action!=0||target!=0))return false;
        if(action==0&&serial<=motion_seq)return !datagram;
    }
    if(op=="A"&&serial<=aim_seq)return !datagram;
    uint64_t ack=0;
    if(!command(g,binding.session,op+" "+std::to_string(++applied)+rest,result,&ack,
                (op!="I"&&op!="X")||serial>motion_seq))return false;
    if(op=="A")aim_seq=std::max(aim_seq,serial);
    if(ack){movement_ack=std::max(movement_ack,serial);motion_seq=std::max(motion_seq,serial);}
    return true;
}


bool PlayerSession::receive(GameHost& world, const std::array<std::string, 2>& codes,
                            LiveRules& rules, const std::string& line) {
    asset_committed=false;simulation_assets_committed=false;
    if (!binding.session) {
        std::istringstream join(line);
        std::string op,code,credential;
        if(!(join>>op>>code>>credential)||op!="JOIN2"||!(join>>std::ws).eof())return false;
        const bool host_ticket=code==codes[0];
        if(!host_ticket&&code!=codes[1])return false;
        const auto digest=credential_digest(credential);if(digest.empty())return false;
        auto joined=world.connect_player(digest);
        if(!joined)return false;
        owner=host_ticket;
        binding=*joined;
        return true;
    }
    std::istringstream envelope(line);
    SceneAddress source;
    uint64_t revision;
    if(!(envelope>>source.universe_id>>source.scene_id>>revision))return false;
    if(source!=binding.address||revision!=epoch)return true;
    std::string payload;
    std::getline(envelope>>std::ws,payload);
    if(payload.starts_with("Q ")){
        std::istringstream fields(payload.substr(2));
        uint64_t seq,asset_serial;std::string op,args;
        if(!(fields>>seq>>asset_serial>>op)||!seq||!asset_serial||!asset_command(op))return false;
        std::getline(fields>>std::ws,args);
        // 持久序号负责重复执行判定，连接序号只用于确认本次网络消息。
        if(seq<=reliable_seq){
            const auto* receipt=world.asset_receipt(binding.player_id,asset_serial);
            if(!receipt){result=NAUTILUS_STALE_REVISION;asset_reply_seq=asset_serial;asset_reply_result=result;return true;}
        }
        reliable_seq=std::max(reliable_seq,seq);
        const auto request=op+" "+args;
        auto outcome=world.transact_asset(binding.player_id,source,asset_serial,request,[&]()->std::optional<int32_t>{
            if(op=="O"){
                std::istringstream org(args);uint32_t action,rights;uint64_t target;
                if(!(org>>action>>target>>rights)||!(org>>std::ws).eof())return std::nullopt;
                return world.organization_action(binding.player_id,action,target,rights);
            }
            if(op=="G"){
                std::istringstream grant(args);uint64_t id,member;
                if(!(grant>>id>>member))return std::nullopt;
                if(!world.directory().players().contains(member))return NAUTILUS_INVALID_ARGUMENT;
            }
            int value=0;
            if(!command(world.surface_scene(source.scene_id),binding.session,
                op+" "+std::to_string(++applied)+" "+args,value))return std::nullopt;
            return value;
        },asset_committed);
        if(!outcome)return false;
        result=*outcome;asset_reply_seq=asset_serial;asset_reply_result=result;return true;
    }
    if(payload.starts_with("V ")){
        std::istringstream request(payload.substr(2));
        int64_t seq;
        uint64_t universe,planet;
        if(!(request>>seq>>universe>>planet)||seq<=0||!(request>>std::ws).eof())return false;
        if(static_cast<uint64_t>(seq)<=reliable_seq)return true;
        reliable_seq=static_cast<uint64_t>(seq);
        result=NAUTILUS_UNKNOWN_PLANET;
        if(auto next=world.visit_planet(binding.player_id,universe,planet)){
            if(binding.address!=next->address){++epoch;applied=0;}
            binding=*next;
            result=NAUTILUS_OK;
        }
        return true;
    }
    if(payload.starts_with("T ")){
        std::istringstream fields(payload.substr(2));
        int64_t seq;
        if(!(fields>>seq)||seq<=0)return false;
        tuning_ack=static_cast<uint64_t>(seq);
        tuning_reply=true;
        tuning_error.clear();
        if(!owner)tuning_error="只有宿主管理员可以修改联机规则";
        else if(tuning_ack<=reliable_seq)tuning_error="调参请求已过期";
        else{
            reliable_seq=tuning_ack;
            try{rules.apply(fields);}
            catch(const std::exception& e){tuning_error=e.what();}
        }
    }else{
        bool accepted=false;
        world.observe_asset_changes([&]{accepted=dispatch(world.surface_scene(binding.address.scene_id),payload,false);});
        simulation_assets_committed=world.has_simulation_assets();
        if(!accepted)return false;
    }
    return true;
}
}
