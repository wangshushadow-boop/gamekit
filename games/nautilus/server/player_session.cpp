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
bool PlayerSession::waiting_for_spawn(const GameHost& world,const std::string& credential){
    const auto key=credential_digest(credential);
    if(key.empty())return false;
    const auto at=world.login_address(key);
    return at&&world.instance_busy(at->instance_id);
}
bool PlayerSession::join(GameHost& world,bool host,const std::string& credential){
    if(binding.session)return false;
    const auto digest=credential_digest(credential);
    if(digest.empty())return false;
    const auto joined=world.connect_player(digest);
    if(!joined)return false;
    binding=*joined;
    owner=host;
    return true;
}

// 预排队与实际执行共用目标解析。等待期间人数变化时，按执行时的目录重新决策。
std::optional<InstanceAddress> PlayerSession::travel_target(const GameHost& world,const net::Command& cmd)const{
    const auto* args=cmd.arguments();
    const auto* scope=cmd.scope();
    if(cmd.operation()!=net::Operation::V||!args||args->size()!=3||!scope||
        scope->universe()!=binding.address.universe_id||scope->instance()!=binding.address.instance_id||
        scope->epoch()!=epoch||cmd.sequence()<=reliable_seq||args->Get(0)<=0||args->Get(1)<0||args->Get(2)<0)return {};
    return world.destination(args->Get(0),args->Get(1),args->Get(2),binding.player_id);
}

bool PlayerSession::receive(GameHost& world,LiveRules& rules,const net::Command& cmd,bool fast){
    asset_committed=false;
    simulation_assets_committed=false;
    const auto seq=cmd.sequence();
    const auto source=binding.address;
    if(cmd.scope()->universe()!=source.universe_id || cmd.scope()->instance()!=source.instance_id || cmd.scope()->epoch()!=epoch)return true;
    const auto kind=cmd.operation();
    const std::string op=net::EnumNameOperation(kind);
    if(kind==net::Operation::Invalid || kind>net::Operation::MAX || seq==0 || seq>INT64_MAX)return false;
    if((cmd.asset_serial()!=0)!=asset_command(op))return false;
    const bool vector_op=kind==net::Operation::I || kind==net::Operation::A;
    if(fast && !vector_op)return false;
    const auto* axes=cmd.axes();
    const auto* args=cmd.arguments();
    const size_t n=args?args->size():0;
    if(n>8 || (axes?axes->size():0)!=(vector_op?6u:0u))return false;
    if(axes)for(double v:*axes)if(!std::isfinite(v))return false;
    if(kind!=net::Operation::T && (cmd.rule_path()||cmd.rule_data()))return false;
    auto arg=[&](unsigned i){return args->Get(i);};
    if(cmd.asset_serial()){
        const auto asset_serial=cmd.asset_serial();
        // 持久序号负责重复执行判定，连接序号只用于确认本次网络消息。
        if(seq<=reliable_seq){
            const auto* receipt=world.asset_receipt(binding.player_id,asset_serial);
            if(!receipt){result=NAUTILUS_STALE_REVISION;asset_reply_seq=asset_serial;asset_reply_result=result;return true;}
        }
        reliable_seq=std::max(reliable_seq,seq);
        std::string request=op;
        if(args)for(auto v:*args)request+=" "+std::to_string(v);
        auto decoded=decode_asset(cmd);
        if(!decoded)return false;
        result=world.transact_asset(binding,++applied,asset_serial,std::move(request),*decoded,asset_committed);
        asset_reply_seq=asset_serial;asset_reply_result=result;return true;
    }
    if(kind==net::Operation::V){
        if(n!=3||arg(0)<=0||arg(1)<0||arg(2)<0||bool(arg(1))==bool(arg(2)))return false;
        if(seq<=reliable_seq)return true;
        const auto target=travel_target(world,cmd);
        reliable_seq=seq;
        result=NAUTILUS_UNKNOWN_PLANET;
        if(!target)return true;
        if(world.instance_busy(target->instance_id)){
            result=NAUTILUS_QUEUE_FULL;
            return true;
        }
        if(auto next=world.move_player(binding.player_id,*target)){
            if(binding.address!=next->address){++epoch;applied=motion_seq=aim_received=0;}
            binding=*next;
            result=NAUTILUS_OK;
        }
        return true;
    }
    if(kind==net::Operation::T){
        if(n || !cmd.rule_path() || !cmd.rule_data())return false;
        tuning_ack=seq;
        tuning_reply=true;
        tuning_error.clear();
        if(!owner)tuning_error="只有宿主管理员可以修改联机规则";
        else if(tuning_ack<=reliable_seq)tuning_error="调参请求已过期";
        else{
            reliable_seq=tuning_ack;
            try{rules.apply(cmd.rule_path()->str(),cmd.rule_data()->str());}
            catch(const std::exception& e){tuning_error=e.what();}
        }
        return true;
    }
    if(!fast){
        if(seq<=reliable_seq){result=NAUTILUS_DENIED;return true;}
        reliable_seq=seq;
    }
    if(kind==net::Operation::I){
        if(n!=3 || (fast && (arg(1)!=0 || arg(2)!=0)))return false;
        if(arg(1)==0 && seq<=motion_seq)return true;
    }
    if(kind==net::Operation::A && seq<=aim_received)return true;
    const bool continuous=seq>motion_seq;
    auto message=decode_input(cmd,continuous);
    if(!message)return false;
    if(fast){
        // 队列满时舍弃不可靠包，不确认，下一次连续输入仍可覆盖。
        if(!world.post_motion(binding,++applied,std::move(*message)))return true;
    }else{
        const auto code=world.dispatch_input(binding,++applied,std::move(*message));
        if(code||(kind!=net::Operation::A&&(kind!=net::Operation::I||arg(1))))result=code;
        simulation_assets_committed=world.has_simulation_assets();
        if(code&&kind!=net::Operation::A)return true;
    }
    if(kind==net::Operation::A)aim_received=seq;
    if((kind==net::Operation::I||kind==net::Operation::X)&&continuous)motion_seq=seq;
    return true;
}
}
