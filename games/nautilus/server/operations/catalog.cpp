#include "catalog.hpp"

namespace nautilus::lan {
Operations operations(const GameHost& world,const InstanceBinding& b){
    Operations out;
    const auto home=world.directory().home(b.player_id);
    out.push_back({"世界","当前位置","实例 "+std::to_string(b.address.instance_id)+
        (home?"  ·  家园星 "+std::to_string(home):"  ·  暂无家园"),{},false,{}});
    if(home){
        const auto dest=world.destination(b.address.universe_id,home,0,b.player_id);
        if(dest&&*dest!=b.address){
            out.push_back({"世界","返回家园","旅行到家园星 "+std::to_string(home),{1,home,dest->instance_id},false,
                [target=*dest](GameHost& host,const InstanceBinding& actor,uint64_t){
                    return host.move_player(actor,target).has_value();
                }});
        }
    }
    party_operations(out,world,b);
    city_operations(out,world,b);
    voyage_operations(out,world,b);
    dungeon_operations(out,world,b);
    boss_operations(out,world,b);
    estate_operations(out,world,b);
    site_operations(out,world,b);
    industry_operations(out,world,b);
    market_operations(out,world,b);
    research_operations(out,world,b);
    care_operations(out,world,b);
    engineering_operations(out,world,b);
    conflict_operations(out,world,b);
    invasion_operations(out,world,b);
    return out;
}

bool execute_operation(GameHost& world,const InstanceBinding& b,uint64_t serial,const std::vector<uint64_t>& args){
    const auto* receipt=world.asset_receipt(b.player_id,serial);
    if(!receipt||args.empty()||!world.idle())return false;
    for(const auto& op:operations(world,b))
        if(op.args==args&&op.apply)return op.apply(world,b,receipt->id);
    return false;
}
}
