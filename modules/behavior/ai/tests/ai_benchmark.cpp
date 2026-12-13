#include "gamekit/ai/decision.hpp"
#include "gamekit/ai/schedule.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <vector>
using namespace gamekit::ai;
using Clock=std::chrono::steady_clock;
int main(){
    Schedule schedule;
    if (!schedule.apply_config({24, {{22, 6, 205, 1}, {6, 18, 101, 1}, {18, 22, 310, 1}}})) return 1;
    const ActionOverride order{23, 27, 42};
    Rule rule{15,90,1,.5f,1,15,0,AI_WEIGHTED};
    const Behavior behaviors[]={{101,1,0,AI_TARGET_NEAR,3},{205,0,0,AI_TARGET_FAR,2},{901,0,0,AI_TARGET_ANY,1}};
    for(uint32_t n:{100,1000,2000,10000}){
        constexpr uint32_t k=16;
        std::vector<Candidate> c(n*k);
        std::vector<DecisionInput> inputs(n);
        std::vector<Intent> out(n);
        std::vector<uint32_t> mask(c.size());
        std::vector<TargetResult> targets(n);
        std::vector<double> perceive,select,batch,matching;
        for(uint32_t i=0;i<n;++i){
            inputs[i]={i*k,k,1,3};
            for(uint32_t j=0;j<k;++j)c[i*k+j]={uint64_t(j+1),float(j+1),float(j*10),float(j%5)/5,0,15,0};
        }
        uint64_t checksum=0;
        for(int sample=0;sample<30;++sample){
            auto start=Clock::now();if(calculate_perception(rule,c,mask)!=0)return 1;
            auto end=Clock::now();perceive.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            start=Clock::now();
            for(uint32_t i=0;i<n;++i)if(select_target(rule,std::span<const Candidate>(c).subspan(i*k,k),targets[i])!=0)return 1;
            end=Clock::now();select.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            start=Clock::now();if(decide_batch(rule,inputs,c,behaviors,out)!=0)return 1;
            end=Clock::now();batch.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            start = Clock::now();
            for (uint32_t i = 0; i < n; ++i) {
                uint32_t action = 0;
                if (schedule.match(i % 48, &order, action) != AI_OK || !action) return 1;
                checksum += action;
            }
            end = Clock::now();
            matching.push_back(std::chrono::duration<double,std::milli>(end-start).count());
            for(uint32_t i=0;i<n;++i){if(!out[i].action||out[i].error||out[i].target_id!=targets[i].id)return 1;checksum+=out[i].target_id;}
            checksum+=mask[0];
        }
        auto report=[](const char* label,auto& a){std::sort(a.begin(),a.end());std::cout<<" "<<label<<"_p50="<<a[14]<<" "<<label<<"_p95="<<a[28]<<" "<<label<<"_p99="<<a[29];};
        std::cout<<"NPCs="<<n<<" candidates_per_npc="<<k<<" samples=30";report("perception",perceive);report("selection",select);report("batch",batch);
        report("schedule",matching);
        std::cout<<" ms checksum="<<checksum<<'\n';
    }
}
