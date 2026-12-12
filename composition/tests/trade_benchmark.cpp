#include "gamekit/composition/trade.hpp"
#include "gamekit/economy/economy_manager.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <vector>
using namespace gamekit::economy;
using Clock=std::chrono::steady_clock;
int main(){
    for(uint32_t n:{100,1000,10000}){
        std::vector<double> trades,reads;uint64_t checksum=0;
        for(int sample=0;sample<30;++sample){
            EconomyManager m;gamekit::inventory::InventoryManager i;
            if(m.register_currency("gold")||m.register_market({1,"market","gold",{{"berry",1,1}}}))return 1;
            auto p=m.create_wallet("gold").value,s=m.create_wallet("gold").value;
            if(m.deposit(1,p,n)||m.deposit(2,s,n))return 1;
            using E=gamekit::inventory::InventoryError;
            if(i.register_template({1,"berry","Berry","food",100,1})!=E::none)return 1;
            auto bag=i.create(1,100).value,stock=i.create(1,100).value;
            if(i.add(stock,"berry",1)!=E::none)return 1;
            auto start=Clock::now();
            for(uint32_t k=0;k<n;++k){
                const uint32_t op=k%2?ECONOMY_SELL:ECONOMY_BUY;
                if(gamekit::composition::trade(m,i,{k+3,"market","berry",op,1,{p,bag},{s,stock}}))return 1;
            }
            trades.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
            std::vector<Record> rows(n);uint32_t written=0;start=Clock::now();
            if(m.ledger().read(2,rows,written)||written!=n)return 1;
            reads.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
            checksum+=m.balance(p).value+rows.back().request_id;
        }
        auto report=[](const char* key,auto& v){std::sort(v.begin(),v.end());std::cout<<" "<<key<<"_p50="<<v[14]<<" "<<key<<"_p95="<<v[28]<<" "<<key<<"_p99="<<v[29];};
        std::cout<<"transactions="<<n<<" samples=30";report("trade",trades);report("ledger",reads);std::cout<<" ms checksum="<<checksum<<'\n';
    }
}
