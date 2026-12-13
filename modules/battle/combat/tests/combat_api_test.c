#include "gamekit/combat/combat_api.h"
#ifdef GAMEKIT_COMBAT_YAML
#include "gamekit/combat/combat_yaml_api.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char** argv){
#ifdef GAMEKIT_COMBAT_YAML
    CHECK(argc==2);
    combat_context* c=combat_create_context();CHECK(c);
    CHECK(combat_load_template(c,argv[1])==COMBAT_OK);
    CHECK(combat_load_template(c,argv[1])==COMBAT_DUPLICATE_TEMPLATE);
    combat_rule rule;
    CHECK(combat_get_rule(c,"missing",&rule)==COMBAT_UNKNOWN_TEMPLATE);
    CHECK(combat_get_rule(c,"melee_basic",&rule)==COMBAT_OK);
    combat_destroy_context(c); /* 规则值独立于 Context */
#else
    (void)argc;
    (void)argv;
    combat_rule rule = {COMBAT_ATTACK_MINUS_DEFENSE,100,1.8f,60,1,1,0,2,COMBAT_OFFENSE_ALL,
                        {COMBAT_ARMOR,COMBAT_RESISTANCE,COMBAT_BLOCK}};
#endif
    CHECK(combat_get_attack_input_stride()==sizeof(combat_attack_input)&&sizeof(combat_attack_input)==48);
    CHECK(combat_get_attack_result_stride()==sizeof(combat_attack_result)&&sizeof(combat_attack_result)==28);
    combat_attack_input input={{COMBAT_HIT_EXTERNAL,1,0,0,.5f},{20,.5f},{5,0,0,.5f,.5f}};
    combat_attack_result result;
    CHECK(combat_resolve_attack(&rule,&input,&result)==0&&result.final_damage==15);
    uint32_t hit=0;CHECK(combat_calculate_hit(&rule,&input.hit,&hit)==0&&hit==1);
    combat_damage_result damage;CHECK(combat_calculate_damage(&rule,&input.damage,&damage)==0&&damage.raw_damage==20);
    combat_defense_result defense;CHECK(combat_calculate_defense(&rule,damage.raw_damage,&input.defense,&defense)==0&&defense.final_damage==15);
    combat_attack_input inputs[2]={input,input};inputs[1].hit.external_hit=0;
    combat_attack_result rows[2];CHECK(combat_resolve_attacks(&rule,inputs,2,rows)==0&&rows[0].final_damage==15&&!rows[1].hit);
    CHECK(combat_resolve_attacks(&rule,NULL,0,NULL)==0);
    CHECK(combat_resolve_attacks(&rule,NULL,1,rows)==COMBAT_INVALID_ARGUMENT);
    puts("combat C ABI passed");
}
