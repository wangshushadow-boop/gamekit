#include "gamekit/combat/combat_calculator.hpp"
#include "gamekit/combat/template_loader.hpp"
#include <cstddef>
#include <filesystem>
#include <unordered_map>
#include <utility>

using namespace gamekit::combat;
struct combat_context { std::unordered_map<std::string,Rule> rules; };
static_assert(sizeof(combat_rule)==32);
static_assert(sizeof(combat_hit_input)==20 && sizeof(combat_damage_input)==8 && sizeof(combat_defense_input)==20);
static_assert(sizeof(combat_attack_input)==48 && offsetof(combat_attack_input,defense)==28);
static_assert(sizeof(combat_attack_result)==28 && offsetof(combat_attack_result,final_damage)==24);
static_assert(sizeof(combat_target_candidate)==16 && sizeof(combat_target_query)==28);
static_assert(sizeof(combat_effect_input)==12 && sizeof(combat_effect_result)==12);

extern "C" {
combat_context* combat_create_context(void){try{return new combat_context;}catch(...){return nullptr;}}
void combat_destroy_context(combat_context* c){delete c;}
combat_error combat_load_template(combat_context* c,const char* path){
    if(!c||!path||!*path)return COMBAT_INVALID_ARGUMENT;
    try{
        auto result=load_template(std::filesystem::u8path(path));
        if(!result)return result.error;
        auto& d=result.value;
        return c->rules.emplace(std::move(d.id),d.rule).second?COMBAT_OK:COMBAT_DUPLICATE_TEMPLATE;
    }catch(...){return COMBAT_INTERNAL_ERROR;}
}
combat_error combat_get_rule(const combat_context* c,const char* id,combat_rule* out){
    if(!c||!id||!out)return COMBAT_INVALID_ARGUMENT;
    try{auto it=c->rules.find(id);if(it==c->rules.end())return COMBAT_UNKNOWN_TEMPLATE;*out=it->second;return COMBAT_OK;}
    catch(...){return COMBAT_INTERNAL_ERROR;}
}
combat_error combat_calculate_hit(const combat_rule* r,const combat_hit_input* i,uint32_t* out){
    return r&&i&&out?calculate_hit(*r,*i,*out):COMBAT_INVALID_ARGUMENT;
}
combat_error combat_calculate_damage(const combat_rule* r,const combat_damage_input* i,combat_damage_result* out){
    return r&&i&&out?calculate_damage(*r,*i,*out):COMBAT_INVALID_ARGUMENT;
}
combat_error combat_calculate_defense(const combat_rule* r,float raw,const combat_defense_input* i,combat_defense_result* out){
    return r&&i&&out?calculate_defense(*r,raw,*i,*out):COMBAT_INVALID_ARGUMENT;
}
combat_error combat_calculate_effect(const combat_effect_input* i,combat_effect_result* out){
    return i&&out?calculate_effect(*i,*out):COMBAT_INVALID_ARGUMENT;
}
combat_error combat_resolve_attack(const combat_rule* r,const combat_attack_input* i,combat_attack_result* out){
    return r&&i&&out?resolve_attack(*r,*i,*out):COMBAT_INVALID_ARGUMENT;
}
combat_error combat_resolve_attacks(const combat_rule* r,const combat_attack_input* i,uint32_t count,combat_attack_result* out){
    if(!r||(count&&(!i||!out)))return COMBAT_INVALID_ARGUMENT;
    if(!count)return valid_rule(*r)?COMBAT_OK:COMBAT_INVALID_ARGUMENT;
    return resolve_attacks(*r,{i,count},{out,count});
}
combat_error combat_query_targets(const combat_target_query* q,const combat_target_candidate* c,uint32_t count,uint32_t* out){
    if(!q||(count&&(!c||!out)))return COMBAT_INVALID_ARGUMENT;
    if(!count)return query_targets(*q,{},{});
    return query_targets(*q,{c,count},{out,count});
}
uint32_t combat_get_attack_input_stride(void){return sizeof(combat_attack_input);}
uint32_t combat_get_attack_result_stride(void){return sizeof(combat_attack_result);}
}
