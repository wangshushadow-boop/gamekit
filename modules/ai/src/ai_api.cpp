#include "gamekit/ai/ai_calculator.hpp"
#include "gamekit/ai/template_loader.hpp"
#include <unordered_map>
#include <utility>
using namespace gamekit::ai;
struct ai_context{std::unordered_map<std::string,Definition> rules;};
static_assert(sizeof(ai_rule)==32&&sizeof(ai_behavior)==20&&sizeof(ai_candidate)==32&&sizeof(ai_target_result)==16);
static_assert(sizeof(ai_decision_input)==16&&sizeof(ai_intent)==24&&sizeof(ai_action_option)==16&&sizeof(ai_vec3)==12&&sizeof(ai_steering_input)==20&&sizeof(ai_formation_input)==12);
namespace {template<class T> std::span<T> rows(T* p,uint32_t n){return n?std::span<T>(p,n):std::span<T>{};}}
extern "C" {
ai_context* ai_create_context(void){try{return new ai_context;}catch(...){return nullptr;}}
void ai_destroy_context(ai_context* c){delete c;}
ai_error ai_load_template(ai_context* c,const char* p){if(!c||!p||!*p)return AI_INVALID_ARGUMENT;try{auto d=load_template(std::filesystem::u8path(p));if(!d)return d.error;return c->rules.emplace(d.value.id,std::move(d.value)).second?AI_OK:AI_DUPLICATE_TEMPLATE;}catch(...){return AI_INTERNAL_ERROR;}}
ai_error ai_get_rule(const ai_context* c,const char* id,ai_rule* out){if(!c||!id||!out)return AI_INVALID_ARGUMENT;try{auto i=c->rules.find(id);if(i==c->rules.end())return AI_UNKNOWN_TEMPLATE;*out=i->second.rule;return AI_OK;}catch(...){return AI_INTERNAL_ERROR;}}
ai_error ai_calculate_perception(const ai_rule* r,const ai_candidate* c,uint32_t n,uint32_t* o){if(!r||(n&&(!c||!o)))return AI_INVALID_ARGUMENT;return calculate_perception(*r,rows(c,n),rows(o,n));}
ai_error ai_select_target(const ai_rule* r,const ai_candidate* c,uint32_t n,ai_target_result* o){if(!r||!o||(n&&!c))return AI_INVALID_ARGUMENT;return select_target(*r,rows(c,n),*o);}
ai_error ai_choose_action(const ai_action_option* i,uint32_t n,uint32_t* o){if(!o||(n&&!i))return AI_INVALID_ARGUMENT;return choose_action(rows(i,n),*o);}
ai_error ai_calculate_steering(const ai_steering_input* i,ai_vec3* o){return i&&o?calculate_steering(*i,*o):AI_INVALID_ARGUMENT;}
ai_error ai_calculate_formation(const ai_formation_input* i,ai_vec3* o,uint32_t n){if(!i||(n&&!o))return AI_INVALID_ARGUMENT;return calculate_formation(*i,rows(o,n));}
ai_error ai_get_behaviors(const ai_context* c,const char* id,const ai_behavior** data,uint32_t* count){
    if(!c||!id||!data||!count)return AI_INVALID_ARGUMENT;
    try{
        const auto it=c->rules.find(id);
        if(it==c->rules.end())return AI_UNKNOWN_TEMPLATE;
        const auto& rules=it->second.behaviors;
        *data=rules.data();
        *count=static_cast<uint32_t>(rules.size());
        return AI_OK;
    }catch(...){return AI_INTERNAL_ERROR;}
}
ai_error ai_decide(const ai_rule* r,const ai_decision_input* i,const ai_candidate* c,uint32_t n,
                   const ai_behavior* b,uint32_t k,ai_intent* o){
    if(!r||!i||!o||(n&&!c)||(k&&!b))return AI_INVALID_ARGUMENT;
    return decide(*r,*i,rows(c,n),rows(b,k),*o);
}
ai_error ai_decide_batch(const ai_rule* r,const ai_decision_input* i,uint32_t n,const ai_candidate* c,uint32_t m,
                         const ai_behavior* b,uint32_t k,ai_intent* o){
    if(!r||(n&&(!i||!o))||(m&&!c)||(k&&!b))return AI_INVALID_ARGUMENT;
    return decide_batch(*r,rows(i,n),rows(c,m),rows(b,k),rows(o,n));
}
}
