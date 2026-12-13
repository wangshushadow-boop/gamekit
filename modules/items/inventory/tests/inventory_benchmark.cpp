#include "gamekit/inventory/inventory_manager.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <vector>
using namespace gamekit::inventory;
using Clock=std::chrono::steady_clock;
static int measure(bool reserve){
    // 每个背包最多 16 槽，比较直接转移和跨堆锁货、交付、撤单。
    for(int n:{100,1000,10000}){
        std::vector<double> times;
        for(int sample=0;sample<30;++sample){
            InventoryManager m;
            if(m.register_template({1,"bread","面包","food",20,200})!=InventoryError::none)return 1;
            auto start=Clock::now();
            for(int i=0;i<n;++i){
                auto a=m.create(16,20000),b=m.create(16,20000);
                if(!a||!b||m.add(a.value,"bread",25)!=InventoryError::none)return 1;
                auto s=m.get_snapshot(a.value);
                if(!s)return 1;
                if(reserve){
                    const ReservationId id=i+1;
                    if(m.reserve(id,a.value,"bread",22)!=InventoryError::none ||
                       m.deliver(id,b.value,5,22)!=InventoryError::none ||
                       m.release(id)!=InventoryError::none)return 1;
                }else if(!m.transfer(a.value,b.value,s.value.items.front().id,5))return 1;
                if(m.get_snapshot(b.value).value.weight_g!=1000)return 1;
            }
            times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
        }
        std::sort(times.begin(),times.end());
        std::cout<<(reserve?"reservation":"transfer")<<" pairs="<<n<<" samples=30 p50="<<times[14]<<" p95="<<times[28]<<" p99="<<times[29]<<" ms\n";
    }
    return 0;
}
int main(){
    return measure(false) || measure(true);
}
