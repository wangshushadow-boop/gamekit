#include "gamekit/actor/registry.hpp"
#include <iostream>
#include <memory>
#include <type_traits>
using namespace gamekit::actor;
struct Unit : Runtime {int cargo=0;};
struct Unique : Runtime {std::unique_ptr<int> payload;};
static_assert(!std::is_assignable_v<decltype((std::declval<Unit&>().id)),ActorId>);
static_assert(!std::is_move_assignable_v<Unit>&&!std::is_copy_assignable_v<Runtime>);
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" "<<#x<<'\n';return 1;}}while(false)
int main(){
    Registry<Unit> units;
    units.append({{4},1});
    units.insert({{8},6},0);
    units.insert({{7},3},1);
    try{units.replace(1,{{4},2});return 1;}catch(const std::invalid_argument&){}
    CHECK(units.index_of(7)==1&&units.index_of(4)==2&&units[0].cargo==6);
    static_assert(std::is_same_v<decltype(units[0].controller()),const ControllerBinding&>);
    CHECK(!units.acquire(77,1,42)&&!units.assign(77,ControllerKind::none));
    CHECK(units.acquire(8,1,42)&&!units.acquire(8,2,43)&&!units.assign(8,ControllerKind::none));
    CHECK(!units.release(8,43,ControllerKind::ai)&&units.release(8,42,ControllerKind::none));
    CHECK(units.acquire(8,2,44)&&!units.release(8,42,ControllerKind::none));
    CHECK(!units.acquire(7,2,45)&&!units.acquire(7,3,44)&&!units.acquire(7,2,44));
    CHECK(units[1].ai_controlled()&&units.restore(units.capture()));
    CHECK(units.acquire(7,3,45)&&units.release(7,45,ControllerKind::ai));
    try{units.append({{9,{ControllerKind::player,2,55}}});return 1;}catch(const std::invalid_argument&){}
    try{units.replace(1,{{9,{ControllerKind::player,3,44}}});return 1;}catch(const std::invalid_argument&){}
    CHECK(units.index_of(7)==1&&!units.index_of(9));
    units.erase(7);
    CHECK(units.index_of(4)==1&&!units.index_of(7));
    const auto saved=units.capture();
    units.replace(0,{{11},5});
    CHECK(!units.index_of(8)&&units.index_of(11)==0&&units[0].cargo==5);
    for(auto invalid:std::vector<Unit>{{{0}},{{8}},{{9,{ControllerKind::player,0,1}}},
        {{9,{ControllerKind::player,3,0}}},{{9,{ControllerKind::ai,1,0}}},
        {{9,{ControllerKind::none,0,1}}},{{9,{ControllerKind(9),0,0}}},
        {{9,{ControllerKind::player,2,45}}},{{9,{ControllerKind::player,3,44}}}}){
        auto bad=saved;
        bad.push_back(invalid);
        CHECK(!units.restore(std::move(bad)));
        CHECK(units.size()==2&&units.index_of(11)==0&&units.index_of(4)==1&&units[0].cargo==5);
    }
    CHECK(units.restore(saved)&&units[0].cargo==6&&units[0].controller().session==44);
    CHECK(units.index_of(8)==0&&!units.index_of(11));
    units[0].cargo=100;
    CHECK(saved[0].cargo==6);
    CHECK(units.restore({})&&!units.size()&&!units.index_of(4));

    // 不可复制的组件也可从外部解码结果恢复，反复扩容、插入和删除不影响编号。
    Registry<Unique> active;
    Registry<Unique>::Snapshot next;
    next.push_back({{1},std::make_unique<int>(1)});
    CHECK(active.restore(std::move(next)));
    for(unsigned i=2;i<=512;++i)active.insert({{i},std::make_unique<int>(i)},i/3);
    for(unsigned i=1;i<=512;i+=2)active.erase(i);
    for(size_t i=0;i<active.size();++i){
        const auto& row=active[i];
        CHECK(row.id%2==0&&row.id==unsigned(*row.payload)&&active.index_of(row.id)==i);
    }
    CHECK(active.size()==256);
}
