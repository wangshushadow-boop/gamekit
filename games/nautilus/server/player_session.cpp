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

bool PlayerSession::receive(GameHost& world,LiveRules& rules,const net::Command& cmd,bool fast){
    asset_committed=false;
    simulation_assets_committed=false;
    const auto seq=cmd.sequence();
    const auto source=binding.address;
    if(cmd.scope()->universe()!=source.universe_id || cmd.scope()->scene()!=source.scene_id || cmd.scope()->epoch()!=epoch)return true;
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
        auto outcome=world.transact_asset(binding.player_id,source,asset_serial,request,[&]()->std::optional<int32_t>{
            if(op=="O"){
                if(n!=3 || !std::in_range<uint32_t>(arg(0)) || arg(1)<0 || !std::in_range<uint32_t>(arg(2)))return std::nullopt;
                return world.organization_action(binding.player_id,arg(0),arg(1),arg(2));
            }
            if(op=="G"){
                if(n!=4 || arg(1)<=0)return std::nullopt;
                if(!world.directory().players().contains(arg(1)))return NAUTILUS_INVALID_ARGUMENT;
            }
            int value=0;
            if(!command(world.surface_scene(source.scene_id),binding.session,
                cmd,++applied,value))return std::nullopt;
            return value;
        },asset_committed);
        if(!outcome)return false;
        result=*outcome;asset_reply_seq=asset_serial;asset_reply_result=result;return true;
    }
    if(kind==net::Operation::V){
        if(n!=2 || arg(0)<=0 || arg(1)<=0)return false;
        const auto universe=arg(0),planet=arg(1);
        if(seq<=reliable_seq)return true;
        reliable_seq=seq;
        result=NAUTILUS_UNKNOWN_PLANET;
        if(auto next=world.visit_planet(binding.player_id,universe,planet)){
            if(binding.address!=next->address){++epoch;applied=0;}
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
    if(kind==net::Operation::A && seq<=aim_seq)return true;
    uint64_t ack=0;
    bool accepted=false;
    auto execute=[&]{
        accepted=command(world.surface_scene(source.scene_id),binding.session,cmd,++applied,result,&ack,
                         (kind!=net::Operation::I && kind!=net::Operation::X)||seq>motion_seq);
    };
    if(fast)execute();
    else{
        world.observe_asset_changes(source,execute);
        simulation_assets_committed=world.has_simulation_assets();
    }
    if(!accepted)return false;
    if(kind==net::Operation::A)aim_seq=seq;
    if(ack){movement_ack=std::max(movement_ack,seq);motion_seq=std::max(motion_seq,seq);}
    return true;
}
}
