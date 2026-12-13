#include "gamekit/ai/ai_api.h"
#ifdef GAMEKIT_AI_YAML
#include "gamekit/ai/ai_yaml_api.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
#ifdef GAMEKIT_AI_YAML
    CHECK(argc==2);
    ai_context* c=ai_create_context();CHECK(c);
    CHECK(ai_load_template(c,argv[1])==0);
    CHECK(ai_load_template(c,argv[1])==AI_DUPLICATE_TEMPLATE);
    ai_rule r;CHECK(ai_get_rule(c,"infantry_target",&r)==0);
    CHECK(ai_get_rule(c,"missing",&r)==AI_UNKNOWN_TEMPLATE);
    const ai_behavior* rules=NULL;uint32_t count=0;
    CHECK(!ai_get_behaviors(c,"infantry_target",&rules,&count)&&count==3&&rules);
    CHECK(ai_get_behaviors(c,"missing",&rules,&count)==AI_UNKNOWN_TEMPLATE);
    const ai_schedule_window* windows = NULL;
    uint64_t period = 0;
    uint32_t size = 0;
    CHECK(ai_get_schedule(c, "infantry_target", &period, &windows, &size) == AI_OK);
    CHECK(period == 24 && size == 1 && windows);
    CHECK(ai_get_schedule(c, "missing", &period, &windows, &size) == AI_UNKNOWN_TEMPLATE);
#else
    (void)argc;
    (void)argv;
    const ai_rule r = {15,90,1,.5f,1,15,0,AI_WEIGHTED};
    const ai_behavior rules[] = {{101,1,0,AI_TARGET_NEAR,5}};
    const uint32_t count = 1;
    const ai_schedule_window windows[] = {{22, 6, 205, 1}};
    const uint64_t period = 24;
    const uint32_t size = 1;
#endif
    ai_candidate candidates[2]={{1,2,0,0,0,15,0},{2,20,0,0,0,15,0}};
    uint32_t mask[2];CHECK(ai_calculate_perception(&r,candidates,2,mask)==0&&mask[0]==1&&mask[1]==0);
    ai_target_result target;CHECK(ai_select_target(&r,candidates,2,&target)==0&&target.id==1);
    ai_decision_input i={0,2,1,3};ai_intent out;
    CHECK(ai_decide(&r,&i,candidates,2,rules,count,&out)==0&&out.action==101);
    CHECK(ai_decide_batch(&r,&i,1,candidates,2,rules,count,&out)==0&&out.target_id==1);
    CHECK(ai_decide_batch(&r,NULL,0,NULL,0,NULL,0,NULL)==0);
    CHECK(ai_decide(&r,&i,candidates,2,NULL,1,&out)==AI_INVALID_ARGUMENT);
    uint32_t scheduled = 0;
    const ai_action_override order = {23, 25, 42};
    CHECK(ai_match_schedule(period, windows, size, 24, &order, &scheduled) == AI_OK && scheduled == 42);
    CHECK(ai_match_schedule(period, windows, size, 25, &order, &scheduled) == AI_OK && scheduled == 205);
    CHECK(ai_match_schedule(period, windows, size, 30, NULL, &scheduled) == AI_OK && !scheduled);
    CHECK(ai_match_schedule(period, NULL, 1, 24, &order, &scheduled) == AI_INVALID_ARGUMENT && !scheduled);
    CHECK(ai_match_schedule(0, windows, size, 24, &order, &scheduled) == AI_INVALID_ARGUMENT && !scheduled);
#ifdef GAMEKIT_AI_YAML
    ai_destroy_context(c);
#endif
    const ai_utility_term terms[] = {{3, 2}, {4, -.5}};
    double score = 0;
    CHECK(ai_score_behavior(terms, 2, &score) == AI_OK && score == 4);
    CHECK(ai_score_behavior(NULL, 1, &score) == AI_INVALID_ARGUMENT && score == 4);
    ai_action_option options[2]={{1,1,2,0},{2,1,3,0}};uint32_t action;
    CHECK(ai_choose_action(options,2,&action)==0&&action==2);
    ai_steering_input steer={{3,0,4},5,0};ai_vec3 v;
    CHECK(ai_calculate_steering(&steer,&v)==0&&v.x==3&&v.z==4);
    ai_formation_input formation={2,2,2};ai_vec3 offsets[2];
    CHECK(ai_calculate_formation(&formation,offsets,2)==0&&offsets[0].x==-1&&offsets[1].x==1);
    puts("AI C API passed");
}
