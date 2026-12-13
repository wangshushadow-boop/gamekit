#include "catalog.hpp"
#include "nautilus/core/timing.hpp"
#include "nautilus/world_services.hpp"
#include <algorithm>

namespace nautilus::lan {
namespace {
using std::to_string;
using Order=WorldServices::Order;

// 同场定向求购，每单分两批。报价只绑定商品和约定，不把每刻变化的签约时间传给客户端。
constexpr uint32_t quantity=2;
constexpr uint64_t price=3,seconds=120;

void offers(Operations& out,const GameHost& world,const InstanceBinding& b,const std::vector<Order>& orders){
    const auto goods=world.services().trade_goods();
    for(const auto& person:world.services().contacts(b)){
        if(!person.together||!person.can_invite)continue;
        const auto seller=world.online_players().at(person.player);
        if(world.directory().character_owner(seller.character_id)!=person.player)continue;
        for(size_t index=0;index<goods.size();++index){
            const auto& item=goods[index];
            if(std::ranges::any_of(orders,[&](const Order& o){
                return !o.expired&&o.remaining&&o.terms.buyer==b.character_id&&
                       o.terms.seller==seller.character_id&&o.terms.item==item;
            }))continue;
            const auto name=world.services().trade_item_name(item);
            const auto detail="单价 "+to_string(price)+" 金币，冻结本人 "+to_string(quantity*price)+
                " 金币。卖方确认后逐件收款。\n有效期 "+to_string(seconds)+" 秒，逾期双方须同场退回余款和在途货物。";
            const uint64_t revision=std::hash<std::string>{}(item+"/"+detail+"/"+to_string(seller.character_id)+
                "/"+to_string(orders.empty()?0:orders.front().terms.order_id))|1ULL;
            out.push_back({"市场","向玩家 "+to_string(person.player)+" 求购 · "+name+" ×"+to_string(quantity),detail,
                {540,person.player,index,revision>>32,revision&UINT32_MAX},true,
                [item,seller,revision](GameHost& host,const InstanceBinding& who,uint64_t tx){
                    const auto now=host.services().event_tick();
                    return host.services().trade(who,seller,{tx,who.character_id,seller.character_id,
                        item,quantity,price,price,revision,now,now+seconds*simulation_hz});
                }});
        }
    }
}

void dispatch(Operations& out,const GameHost& world,const InstanceBinding& seller,const Order& order,
              const std::string& label,const std::string& detail){
    const auto& t=order.terms;
    const auto& services=world.services();
    const auto instance=seller.address.instance_id;
    if(world.directory().kind(instance)!=SceneKind::surface)return;
    const auto planet=world.surface_scene(instance).planet_id();
    if(world.directory().owner(planet)!=seller.player_id)return;
    for(const auto& site:services.buildings(planet)){
        if(site.owner!=seller.player_id)continue;
        const auto supply=services.supply(site.id);
        if(!supply||supply->available.freight<1||supply->path.empty()||
           services.event_tick()+supply->path.size()-1>=t.due_at)continue;
        const auto route="设施 #"+to_string(supply->path.front())+" → #"+to_string(site.id)+
            " · 第 "+to_string(supply->period)+" 班，扣货并占用 1 单位运力。签收时卖方须在线。";
        for(const auto& person:services.contacts(seller)){
            if(!person.together||!person.can_invite)continue;
            const auto carrier=world.online_players().at(person.player);
            if(carrier.character_id==t.buyer||world.directory().character_owner(carrier.character_id)!=person.player)continue;
            const uint64_t key=std::hash<std::string>{}(route+"/"+to_string(supply->network_revision)+
                "/"+to_string(carrier.character_id)+"/"+to_string(t.revision));
            out.push_back({"市场","委托玩家 "+to_string(person.player)+" 承运 · "+label+" ×1 → #"+to_string(site.id),
                detail+"\n"+route,{542,t.order_id,person.player,site.id,order.remaining,key>>32,key&UINT32_MAX},true,
                [carrier,id=t.order_id,revision=t.revision,dest=site.id,period=supply->period]
                (GameHost& host,const InstanceBinding& who,uint64_t tx){
                    return host.services().dispatch_order(who,carrier,id,tx,1,revision,dest,period).has_value();
                }});
        }
    }
}

void contract(Operations& out,const GameHost& world,const InstanceBinding& b,const Order& order){
    const auto& t=order.terms;
    const auto id=t.order_id,revision=t.revision;
    const bool buying=t.buyer==b.character_id;
    const auto peer=buying?t.seller:t.buyer;
    const auto partner=world.directory().character_owner(peer);
    const auto it=world.online_players().find(partner);
    const bool together=it!=world.online_players().end()&&it->second.character_id==peer&&it->second.address==b.address;
    const auto label="#"+to_string(id)+" "+world.services().trade_item_name(t.item);
    const auto delivered=t.quantity-order.remaining;
    const auto now=world.services().event_tick();
    auto detail=std::string(buying?"卖方":"买方")+"玩家 "+to_string(partner)+" · 单价 "+to_string(t.ask)+
        " 金币 · 已交 "+to_string(delivered)+"/"+to_string(t.quantity)+"\n已付 "+to_string(delivered*t.ask)+
        (order.expired?" · 已退 ":" · 冻结 ")+to_string(order.remaining*t.ask)+" 金币";
    if(order.pending_delivery)detail+=" · 在途 #"+to_string(order.pending_delivery);
    if(!order.remaining||order.expired){
        out.push_back({"市场",(order.expired?"已退回 · ":"已结清 · ")+label,detail,{},false,{}});
        return;
    }
    if(now>=t.due_at){
        detail+="\n双方同场办理。余款退给买方，在途货物归还卖方，需留出背包空间。";
        if(together)out.push_back({"市场","逾期退回 · "+label,detail,
            {545,id,order.remaining,revision>>32,revision&UINT32_MAX},true,
            [buying,other=it->second,id](GameHost& host,const InstanceBinding& who,uint64_t tx){
                return host.services().expire(buying?who:other,buying?other:who,id,tx);
            }});
        else out.push_back({"市场","逾期待退 · "+label,detail,{},false,{}});
        return;
    }
    // 倒计时只写入状态行，确认中的操作详情应保持稳定。
    const auto remaining="\n剩余 "+to_string((t.due_at-now+simulation_hz-1)/simulation_hz)+" 秒。";
    if(!buying&&!order.pending_delivery){
        if(together)out.push_back({"市场","当面交割 · "+label+" ×1",detail+"\n确认后从本人背包扣货并立即收款。",
            {541,id,order.remaining,revision>>32,revision&UINT32_MAX},true,
            [buyer=it->second,id,revision](GameHost& host,const InstanceBinding& who,uint64_t tx){
                return host.services().fulfill(buyer,who,id,tx,1,revision);
            }});
        const auto count=out.size();
        dispatch(out,world,b,order,label,detail);
        if(!together&&out.size()==count)detail+="\n买方同场可当面交割。星主也可排班供电，预留仓库运力并委托同场第三人。";
    }
    out.push_back({"市场",(order.pending_delivery?"运输中 · ":buying?"求购中 · ":"待发货 · ")+label,detail+remaining,{},false,{}});
}

void delivery(Operations& out,const GameHost& world,const InstanceBinding& b,const WorldServices::Consignment& cargo){
    const auto& s=cargo.shipment;
    const auto now=world.services().event_tick();
    const auto title="运单 #"+to_string(cargo.delivery)+" · "+to_string(s.load)+" 件";
    auto detail="星球 "+to_string(s.planet)+" · 设施 #"+to_string(s.origin)+" → #"+to_string(s.destination)+"\n";
    if(now>=cargo.due_at)detail+="已逾期，等待买卖双方办理退回。";
    else if(world.directory().mounts().at(b.address.instance_id).planet_id!=s.planet)detail+="请返回发货星球签收。";
    else if(!cargo.seller_online)detail+="卖方离线，暂不能签收。";
    else if(!s.path.empty()&&now<s.arrival_tick)detail+="运输中，到达后可签收。";
    else{
        const bool reroute=s.path.empty();
        detail+=reroute?"线路中断，待星主恢复线路后重新发运。":"签收后卖方收款。买方异地、离线或满包时转投邮件。";
        out.push_back({"承运",(reroute?"重排线路 · ":"签收 · ")+title,detail,
            {543,cargo.delivery,reroute,s.arrival_tick>>32,s.arrival_tick&UINT32_MAX},true,
            [id=cargo.delivery,reroute](GameHost& host,const InstanceBinding& who,uint64_t){
                auto& services=host.services();
                const auto before=services.checkpoint_revision();
                return services.deliver_order(who,id)||(reroute&&services.checkpoint_revision()!=before);
            }});
        return;
    }
    out.push_back({"承运",title,detail,{},false,{}});
}
}

void market_operations(Operations& out,const GameHost& world,const InstanceBinding& b){
    if(world.directory().character_owner(b.character_id)!=b.player_id)return;
    const auto& services=world.services();
    for(const auto& parcel:services.parcels(b)){
        out.push_back({"邮件","领取 · "+services.trade_item_name(parcel.item)+" ×"+to_string(parcel.quantity),
            "订单 #"+to_string(parcel.order)+" · 附件 #"+to_string(parcel.delivery)+"。背包满时保留待领。",
            {544,parcel.delivery},false,[id=parcel.delivery](GameHost& host,const InstanceBinding& who,uint64_t){
                return host.services().claim_delivery(who,id);
            }});
    }
    for(const auto& cargo:services.consignments(b))delivery(out,world,b,cargo);
    const auto orders=services.orders_for(b);
    for(const auto& order:orders)contract(out,world,b,order);
    offers(out,world,b,orders);
}
}
