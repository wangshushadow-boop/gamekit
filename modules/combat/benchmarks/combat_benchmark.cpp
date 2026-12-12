#include "gamekit/combat/combat_calculator.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <vector>
using namespace gamekit::combat;
using Clock=std::chrono::steady_clock;
int main(){
    const Rule r{COMBAT_ATTACK_MINUS_DEFENSE,100,1.8f,60,1,1,.2f,2,COMBAT_OFFENSE_ALL,{COMBAT_ARMOR,COMBAT_RESISTANCE,COMBAT_BLOCK}};
    for(std::size_t n:{100,1000,10000,100000}){
        std::vector<AttackInput> inputs(n,{{COMBAT_HIT_GEOMETRY,0,1.5f,30,.5f},{20,.5f},{5,.1f,.1f,.5f,.5f}});
        for(std::size_t k=0;k<n;++k){inputs[k].hit.distance_m=k%3==0?2.5f:1.5f;inputs[k].damage.critical_roll=float(k%100)/100;}
        std::vector<AttackResult> rows(n);
        std::vector<double> times;
        double checksum=0;
        for(int sample=0;sample<30;++sample){
            auto start=Clock::now();
            if(resolve_attacks(r,inputs,rows)!=COMBAT_OK)return 1;
            times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
            for(const auto& row:rows){if(row.error)return 1;checksum+=row.final_damage;}
        }
        std::sort(times.begin(),times.end());
        std::cout<<"attacks="<<n<<" samples=30 p50="<<times[14]<<" p95="<<times[28]<<" p99="<<times[29]<<" ms checksum="<<checksum<<'\n';
    }
}
