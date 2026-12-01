#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace nautilus {
namespace {
using E=gamekit::inventory::InventoryError;
constexpr std::size_t max_buildings=128;
constexpr uint64_t max_building_id=9007199254740991ULL;
const char* building_item(uint32_t kind){return kind==NAUTILUS_BENCH?"nautilus_bench":"nautilus_cabin";}
double footprint(uint32_t kind){return kind==NAUTILUS_BENCH?.65:1.25;}
bool valid_kind(uint32_t kind){return kind==NAUTILUS_BENCH||kind==NAUTILUS_CABIN;}
}
void Game::init_home(){
    // 固定的初版资源点布局；其位姿由游戏核心提供，渲染器不维护第二份数据。
    const double x[]={1.7,-1.7,6,-6},z[]={.8,.8,3,3};
    for(std::size_t i=0;i<resources_.size();++i)
        resources_[i]={place(x[i],z[i],config_.radius).p,0,i%2?NAUTILUS_STONE:NAUTILUS_WOOD,0};
}
void Game::update_home(double dt){
    // 游戏时间只随固定模拟步推进，浏览器挂起时不做离线补算。
    day_fraction_=std::fmod(day_fraction_+dt/config_.day_length_s,1.);
    for(auto& r:resources_)r.ready=std::max(0.,r.ready-dt);
}
void Game::gather(uint32_t kind){
    nautilus_resource* best=nullptr;double nearest=config_.reach;
    for(auto& r:resources_)if(r.kind==kind&&r.ready==0){
        const auto d=distance(actors_[0].pose.p,r.p);
        if(d<=nearest){nearest=d;best=&r;}
    }
    if(!best){say(NAUTILUS_RESOURCE_MISSING);return;}
    if(inventory_.add(bag_,kind==NAUTILUS_WOOD?"nautilus_wood":"nautilus_stone",1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    best->ready=config_.resource_regrow_s;say(NAUTILUS_GATHERED);
}
void Game::craft(uint32_t kind){
    if(distance(actors_[0].pose.p,home_)>config_.shop_reach){say(NAUTILUS_SHOP_FAR);return;}
    uint32_t wood=kind==NAUTILUS_BENCH?config_.bench_wood:config_.cabin_wood;
    uint32_t stone=kind==NAUTILUS_CABIN?config_.cabin_stone:0;
    if(item_count(bag_,"nautilus_wood")<wood||item_count(bag_,"nautilus_stone")<stone){say(NAUTILUS_NEED_MATERIALS);return;}
    const auto old=inventory_.get_snapshot(bag_);
    if(!old)throw std::runtime_error("craft inventory");
    // 保守容量规则：必须先能放入成品。预检原料后，添加成品与扣减原料之间不分配内存。
    // Inventory add 失败不改变背包；下列 remove 只操作已验证的不同定义和原有 ID。
    if(inventory_.add(bag_,building_item(kind),1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    for(const auto& i:old.value.items){
        auto* remaining=i.definition_id=="nautilus_wood"?&wood:i.definition_id=="nautilus_stone"?&stone:nullptr;
        if(!remaining||!*remaining)continue;
        const auto n=std::min(*remaining,i.quantity);
        if(inventory_.remove(bag_,i.id,n)!=E::none)throw std::runtime_error("craft invariant");
        *remaining-=n;
    }
    say(NAUTILUS_CRAFTED);
}
bool Game::building_blocks(Vec3 p,double margin) const{
    return std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& b){return distance(p,b.p)<footprint(b.kind)+margin;});
}
bool Game::can_place(Vec3 p,uint32_t kind) const{
    const auto r=footprint(kind);
    if(distance(p,home_)<1.8+r||distance(p,rock_)<1.2+r||distance(p,Pose{}.p)<r+.5)return false;
    for(const auto& node:resources_)if(distance(p,node.p)<.65+r)return false;
    for(const auto& bush:bushes_)if(distance(p,bush.p)<.55+r)return false;
    for(const auto& b:buildings_)if(distance(p,b.p)<footprint(b.kind)+r+.1)return false;
    return true;
}
void Game::place_building(uint32_t kind){
    if(!item_count(bag_,building_item(kind))){say(NAUTILUS_NEED_MATERIALS);return;}
    if(buildings_.size()>=max_buildings||next_building_id_>max_building_id){say(NAUTILUS_BUILDING_LIMIT);return;}
    auto pose=actors_[0].pose;
    advance(pose,2.5/config_.radius);
    if(!can_place(pose.p,kind)){say(NAUTILUS_PLACE_BLOCKED);return;}
    // 先预留建筑存储；扣除成品后只执行不分配的值写入。
    buildings_.reserve(buildings_.size()+1);
    if(take_item(bag_,building_item(kind))){
        buildings_.push_back({pose.p,pose.f,next_building_id_++,kind,0});
        say(NAUTILUS_PLACED);
    }
}
void Game::remove_building(){
    auto best=buildings_.end();double nearest=config_.reach;
    for(auto i=buildings_.begin();i!=buildings_.end();++i){
        const auto d=distance(actors_[0].pose.p,i->p);
        if(d<=nearest){nearest=d;best=i;}
    }
    if(best==buildings_.end()){say(NAUTILUS_NO_BUILDING);return;}
    if(inventory_.add(bag_,building_item(best->kind),1)!=E::none){say(NAUTILUS_BAG_FULL);return;}
    buildings_.erase(best);say(NAUTILUS_REMOVED);
}
nautilus_home_state Game::home_state() const{
    nautilus_home_state out{player_id_,planet_id_,day_fraction_,item_count(bag_,"nautilus_wood"),item_count(bag_,"nautilus_stone"),
        item_count(bag_,"nautilus_bench"),item_count(bag_,"nautilus_cabin"),static_cast<uint32_t>(buildings_.size()),
        config_.bench_wood,config_.cabin_wood,config_.cabin_stone,{}};
    std::copy(resources_.begin(),resources_.end(),out.resources);return out;
}
nautilus_save_v3_header Game::save_v3() const{
    const auto state=home_state();auto base=save_v2();base.base.version=3;
    nautilus_save_v3_header out{base,player_id_,planet_id_,day_fraction_,state.wood,state.stone,state.benches,state.cabins,state.building_count,0,{},next_building_id_};
    for(std::size_t i=0;i<resources_.size();++i)out.resource_ready[i]=resources_[i].ready;
    return out;
}
bool Game::restore_home(const nautilus_save_v3_header& s,std::span<const nautilus_building> buildings){
    // 仅在候选会话中恢复，外层 C API 成功后整体替换。
    if(s.base.base.version!=3||s.reserved||s.player_id!=player_id_||s.planet_id!=planet_id_||
        !std::isfinite(s.day_fraction)||s.day_fraction<0||s.day_fraction>=1||
        s.building_count!=buildings.size()||buildings.size()>max_buildings||
        !s.next_building_id||s.next_building_id>max_building_id+1)return false;
    for(auto ready:s.resource_ready)if(!std::isfinite(ready)||ready<0||ready>config_.resource_regrow_s)return false;
    for(const auto& b:buildings){
        if(b.reserved||!valid_kind(b.kind)||!b.id||b.id>=s.next_building_id||!valid_pose({b.p,b.f})||
            !can_place(b.p,b.kind)||distance(actors_[0].pose.p,b.p)<footprint(b.kind)||
            std::any_of(buildings_.begin(),buildings_.end(),[&](const auto& old){return old.id==b.id;}))return false;
        buildings_.push_back(b);
    }
    for(const auto& [name,count]:{std::pair{"nautilus_wood",s.wood},std::pair{"nautilus_stone",s.stone},
        std::pair{"nautilus_bench",s.benches},std::pair{"nautilus_cabin",s.cabins}})
        if(count&&inventory_.add(bag_,name,count)!=E::none)return false;
    for(std::size_t i=0;i<resources_.size();++i)resources_[i].ready=s.resource_ready[i];
    day_fraction_=s.day_fraction;next_building_id_=s.next_building_id;return true;
}
}
