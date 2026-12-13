#include "../server/interest.hpp"
#include <iostream>
#include <stdexcept>

using namespace nautilus::lan;
namespace {
constexpr double radius_m=256;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
nautilus_actor actor(uint64_t id,double meters,double radius){
    nautilus_actor row{};
    row.id=id;
    row.p={std::sin(meters/radius),std::cos(meters/radius),0};
    return row;
}
void boundary(const InterestRules& rules){
    nautilus::SceneIndex cells(nautilus::SphericalSpace{radius_m},4);
    InterestWorld world(rules,cells);
    world.actors={actor(1,0,radius_m),actor(2,30,radius_m),actor(3,80,radius_m),actor(4,150,radius_m),actor(5,166,radius_m)};
    for(auto& a:world.actors)cells.put(a.id,a.p,nautilus::Layer::actor);
    world.index_actors();
    Interest set;
    const auto& members=set.subscriptions.members();
    const std::unordered_set<uint64_t> online{1,2,4,5};
    set.select(world,1,2,online);
    check(set.delta.entered.size()==4&&members.at(2).period==2&&members.at(3).period==5&&
          members.at(4).period==10,"distance tiers");
    check(set.players==std::vector<uint64_t>({1,2,4}),"player and NPC roster");
    std::unordered_map<uint64_t,int> counts;
    for(unsigned t=4;t<=102;t+=2){
        set.select(world,1,t,online);
        for(auto id:set.delta.updates)++counts[id];
        check(set.delta.entered.empty()&&set.delta.left.empty(),"stable membership");
    }
    check(counts[2]==50&&counts[3]==20&&counts[4]==10,"delivery cadence");
    auto move=[&](double meters,unsigned tick){
        world.actors[3]=actor(4,meters,radius_m);
        cells.put(4,world.actors[3].p,nautilus::Layer::actor);
        set.select(world,1,tick,online);
    };
    // 同一球面方向的轻微长度误差不改变订阅等级。
    world.actors[1].p=nautilus::scale(actor(2,30.01,radius_m).p,.9991);
    cells.put(2,world.actors[1].p,nautilus::Layer::actor);
    set.select(world,1,103,online);
    check(members.at(2).period==rules.mid_ticks,"normalised AOI boundary");
    move(165,104);
    check(members.contains(4),"inclusive retention radius");
    move(166,106);
    check(set.delta.left==std::vector<uint64_t>{4},"explicit removal");
    move(158,108);
    check(!members.contains(4),"hysteresis");
    move(149,110);
    check(set.delta.entered==std::vector<uint64_t>{4}&&std::count(set.delta.updates.begin(),set.delta.updates.end(),4),"reenter with baseline");
    world.enemies[1]={5};
    set.select(world,1,112,online);
    check(members.at(5).priority&&members.at(5).period==2,"distant combat priority");
    auto limited=rules;
    limited.motion_rows=1;
    auto due=set.motion_updates(1,112,limited);
    check(due.size()==1&&due.front().id==5,"remote motion priority and budget");
    set.motion_sent[5]=112;
    due=set.motion_updates(1,113,limited);
    check(due.size()==1&&due.front().id==2,"independent motion clock");
    world.enemies.clear();
    set.fighting_until[5]=116;
    set.select(world,1,116,online);
    check(members.contains(5),"hit retention");
    set.select(world,1,118,online);
    check(!members.contains(5)&&!set.motion_sent.contains(5),"combat expiry");
    world.enemies[1]={5};
    set.select(world,1,120,online);
    check(set.delta.entered==std::vector<uint64_t>{5},"priority reentry baseline");
}
void load(const InterestRules& rules,size_t count,bool dense){
    nautilus::SceneIndex cells(nautilus::SphericalSpace{radius_m},4);
    InterestWorld world(rules,cells);
    std::unordered_set<uint64_t> online;
    for(size_t i=0;i<count;++i){
        const double arc=dense?double(i%20):2*std::numbers::pi*radius_m*i/count;
        world.actors.push_back(actor(i+1,arc,radius_m));
        online.insert(i+1);
    }
    for(auto& a:world.actors)cells.put(a.id,a.p,nautilus::Layer::actor);
    world.index_actors();
    std::vector<Interest> views(count);
    // 30 个模拟步覆盖最密场景首轮入场，再核对每个接收方的预算与公平性。
    size_t rows=0;
    for(unsigned tick=2;tick<=30;tick+=2){
        rows=0;
        for(size_t i=0;i<count;++i){
            auto& view=views[i];
            view.select(world,i+1,tick,online);
            check(view.delta.updates.front()==i+1&&view.delta.updates.size()<=rules.snapshot_rows,"per-peer budget");
            rows+=view.delta.updates.size();
        }
    }
    const size_t expected=dense?count:1+2*size_t(150*count/(2*std::numbers::pi*radius_m));
    for(const auto& view:views)check(view.subscriptions.members().size()==expected,"complete membership under budget");
    std::cout<<count<<(dense?" clustered":" spread")<<": members/peer="<<expected<<", rows at step 30="<<rows<<'\n';
}
}
int main(int argc,char** argv){
    check(argc==2,"data directory");
    const auto rules=load_interest_rules(argv[1]);
    boundary(rules);
    for(auto n:{32,128,512})for(bool dense:{false,true})load(rules,n,dense);
}
