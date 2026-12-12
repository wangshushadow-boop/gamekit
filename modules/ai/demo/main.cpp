#include "gamekit/ai/ai_calculator.hpp"
#include "gamekit/ai/template_loader.hpp"
#include <array>
#include <iostream>
using namespace gamekit::ai;
int main(int argc,char** argv){
    if(argc!=2)return 1;
    auto d=load_template(argv[1]);if(!d)return 1;
    std::array<Candidate,2> candidates{{{1,2,0,0,0,15,0},{2,6,30,0,0,15,0}}};
    Intent out{};
    if(decide(d.value.rule,{0,2,1,3},candidates,d.value.behaviors,out)!=0)return 1;
    std::cout<<"target="<<out.target_id<<" action="<<out.action<<" score="<<out.score<<'\n';
    return out.target_id==1&&out.action==101?0:1;
}
