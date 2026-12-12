#include "gamekit/actor/registry.hpp"
#include <iostream>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>
using namespace gamekit::actor;
struct Unit : Runtime {int cargo=0;};
struct Unique : Runtime {std::unique_ptr<int> payload;};
static_assert(!std::is_assignable_v<decltype((std::declval<Unit&>().id)),ActorId>);
static_assert(!std::is_move_assignable_v<Unit>&&!std::is_copy_assignable_v<Runtime>);
#define CHECK(x) do{if(!(x)){std::cerr<<__LINE__<<" "<<#x<<'\n';return 1;}}while(false)
int main(){
    Registry<Unit> units;
    CHECK(units.append({{4},1}));
    CHECK(units.insert(0,{{8},6}));
    CHECK(units.insert(1,{{7},3}));
    CHECK(!units.append({{0}})&&!units.append({{7}}));
    CHECK(!units.insert(4,{{5}})&&!units.replace(3,{{5}})&&!units.erase(5));
    CHECK(!units.replace(1,{{4},2})&&!units.replace(1,{{0},2}));
    CHECK(units[1].controller().kind==ControllerKind::none);
    CHECK(!units.find(0)&&!units.find_by_session(0)&&units.find(7)==&units[1]);
    CHECK(units.index_of(7)==1&&units.index_of(4)==2&&units[0].cargo==6);
    static_assert(std::is_same_v<decltype(units[0].controller()),const ControllerBinding&>);
    CHECK(!units.acquire(77,1,42)&&!units.assign(77,ControllerKind::none));
    CHECK(!units.assign(7,ControllerKind::player)&&!units.assign(7,ControllerKind(9)));
    CHECK(!units.acquire(8,0,42)&&!units.acquire(8,1,0));
    CHECK(units.acquire(8,1,42)&&!units.acquire(8,2,43)&&!units.assign(8,ControllerKind::none));
    CHECK(!units.release(8,42,ControllerKind::player)&&units.find_by_session(42)==units.find(8));
    CHECK(!units.release(8,43,ControllerKind::ai)&&units.release(8,42,ControllerKind::none));
    CHECK(units.acquire(8,2,44)&&!units.release(8,42,ControllerKind::none));
    const auto& view=std::as_const(units);
    CHECK(!view.find_by_session(42)&&view.find_by_session(44)==view.find(8));
    CHECK(units.replace(0,{{8,{ControllerKind::player,2,44}},6}));
    CHECK(!units.acquire(7,2,45)&&!units.acquire(7,3,44)&&!units.acquire(7,2,44));
    CHECK(units.assign(7,ControllerKind::ai)&&units[1].ai_controlled());
    CHECK(units.restore(units.capture()));
    CHECK(units.acquire(7,3,45)&&units.release(7,45,ControllerKind::ai));
    CHECK(!units.append({{9,{ControllerKind::player,2,55}}}));
    CHECK(!units.replace(1,{{9,{ControllerKind::player,3,44}}}));
    CHECK(units.index_of(7)==1&&!units.index_of(9));
    CHECK(units.erase(7));
    CHECK(units.index_of(4)==1&&!units.index_of(7));
    const auto saved=units.capture();
    CHECK(units.replace(0,{{11},5})&&!units.find_by_session(44));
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
    Registry<Unit> other;
    CHECK(other.restore(saved)&&other.find_by_session(44)&&other.find_by_session(44)->cargo==6);
    CHECK(units.erase(8)&&!units.find_by_session(44)&&other.find_by_session(44));
    // 释放后允许在原表重新绑定同一玩家与会话，不影响恢复出的另一个实例。
    CHECK(units.acquire(4,2,44)&&units.find_by_session(44)==units.find(4));
    CHECK(other.find_by_session(44)==other.find(8));
    CHECK(units.restore({})&&!units.size()&&!units.index_of(4)&&!units.find_by_session(44));

    // 不可复制的组件也可从外部解码结果恢复，反复扩容、插入和删除不影响编号。
    Registry<Unique> active;
    Registry<Unique>::Snapshot next;
    next.push_back({{1},std::make_unique<int>(1)});
    CHECK(active.restore(std::move(next)));
    CHECK(!active.append(std::move(active[0]))&&active[0].payload);
    CHECK(active.replace(0,std::move(active[0]))&&active[0].payload);
    for(unsigned i=2;i<=512;++i)CHECK(active.insert(i/3,{{i},std::make_unique<int>(i)}));
    for(unsigned i=1;i<=512;i+=2)CHECK(active.erase(i));
    for(size_t i=0;i<active.size();++i){
        const auto& row=active[i];
        CHECK(row.id%2==0&&row.id==unsigned(*row.payload)&&active.index_of(row.id)==i);
    }
    CHECK(active.size()==256);
}
