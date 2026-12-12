#include "gamekit/ai/ai_api.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
    CHECK(argc==2);
    ai_context* c=ai_create_context();CHECK(c);
    CHECK(ai_load_template(c,argv[1])==0);
    CHECK(ai_load_template(c,argv[1])==AI_DUPLICATE_TEMPLATE);
    ai_rule r;CHECK(ai_get_rule(c,"infantry_target",&r)==0);
    CHECK(ai_get_rule(c,"missing",&r)==AI_UNKNOWN_TEMPLATE);
    const ai_behavior* rules=NULL;uint32_t count=0;
    CHECK(!ai_get_behaviors(c,"infantry_target",&rules,&count)&&count==3&&rules);
    CHECK(ai_get_behaviors(c,"missing",&rules,&count)==AI_UNKNOWN_TEMPLATE);
    ai_candidate candidates[2]={{1,2,0,0,0,15,0},{2,20,0,0,0,15,0}};
    uint32_t mask[2];CHECK(ai_calculate_perception(&r,candidates,2,mask)==0&&mask[0]==1&&mask[1]==0);
    ai_target_result target;CHECK(ai_select_target(&r,candidates,2,&target)==0&&target.id==1);
    ai_decision_input i={0,2,1,3};ai_intent out;
    CHECK(ai_decide(&r,&i,candidates,2,rules,count,&out)==0&&out.action==101);
    CHECK(ai_decide_batch(&r,&i,1,candidates,2,rules,count,&out)==0&&out.target_id==1);
    CHECK(ai_decide_batch(&r,NULL,0,NULL,0,NULL,0,NULL)==0);
    CHECK(ai_decide(&r,&i,candidates,2,NULL,1,&out)==AI_INVALID_ARGUMENT);
    ai_destroy_context(c);
    ai_action_option options[2]={{1,1,2,0},{2,1,3,0}};uint32_t action;
    CHECK(ai_choose_action(options,2,&action)==0&&action==2);
    ai_steering_input steer={{3,0,4},5,0};ai_vec3 v;
    CHECK(ai_calculate_steering(&steer,&v)==0&&v.x==3&&v.z==4);
    ai_formation_input formation={2,2,2};ai_vec3 offsets[2];
    CHECK(ai_calculate_formation(&formation,offsets,2)==0&&offsets[0].x==-1&&offsets[1].x==1);
    puts("AI C API passed");
}
