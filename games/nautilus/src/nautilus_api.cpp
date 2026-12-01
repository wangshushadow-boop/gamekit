#include "nautilus/universe.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <new>
struct nautilus_context {
    std::filesystem::path root;
    uint32_t seed,style=NAUTILUS_LEGACY;
    uint64_t player_id=1,planet_id=1;
    std::unique_ptr<nautilus::Game> game;
    std::unique_ptr<nautilus::Universe> universe;
    bool legacy_allowed=true;
    nautilus::Game* active() noexcept{return universe?&universe->game():game.get();}
    const nautilus::Game* active()const noexcept{return universe?&universe->game():game.get();}
    bool can_restore_legacy()const noexcept{return !universe||(legacy_allowed&&universe->can_import());}
    void install(std::unique_ptr<nautilus::Game> next){if(universe){universe->adopt(std::move(next));legacy_allowed=false;}else game=std::move(next);}
};
static_assert(sizeof(nautilus_actor)==80 && offsetof(nautilus_actor,id)==48 && offsetof(nautilus_actor,kind)==68);
static_assert(sizeof(nautilus_snapshot)==432 && offsetof(nautilus_snapshot,radius)==368 && offsetof(nautilus_snapshot,tick)==400 && offsetof(nautilus_snapshot,bush_count)==428);
static_assert(sizeof(nautilus_save_header)==80 && offsetof(nautilus_save_header,friendship)==56);
static_assert(sizeof(nautilus_shop_state)==80 && sizeof(nautilus_save_v2_header)==120);
static_assert(sizeof(nautilus_resource)==40 && sizeof(nautilus_building)==64 && sizeof(nautilus_home_state)==216 && sizeof(nautilus_save_v3_header)==208);
static_assert(sizeof(nautilus_planet_state)==40 && sizeof(nautilus_terrain_sample)==8 && sizeof(nautilus_save_v4_header)==336);
static_assert(sizeof(nautilus_planet_record)==56 && sizeof(nautilus_universe_state)==40 && sizeof(nautilus_weather_state)==48);
static_assert(sizeof(nautilus_bush)==32 && sizeof(nautilus_event)==16);
namespace {
template<class F> nautilus_error guard(F&& f){try{return f();}catch(...){return NAUTILUS_INTERNAL_ERROR;}}
}
extern "C" {
nautilus_error nautilus_create(const char* root,uint32_t seed,nautilus_context** out){
    return nautilus_create_world(root,seed,1,1,out);
}
nautilus_error nautilus_create_world(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,nautilus_context** out){
    return nautilus_create_planet(root,seed,player_id,planet_id,NAUTILUS_LEGACY,out);
}
nautilus_error nautilus_create_planet(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,nautilus_context** out){
    if(!root||!*root||!out||!player_id||!planet_id||style>NAUTILUS_SNOW)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto path=std::filesystem::u8path(root);
        auto c=std::make_unique<nautilus_context>();
        c->root=path;c->seed=seed;c->style=style;c->player_id=player_id;c->planet_id=planet_id;
        c->game=std::make_unique<nautilus::Game>(path,seed,player_id,planet_id,style);
        *out=c.release();return NAUTILUS_OK;
    }catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_CONFIG_ERROR;}
}
void nautilus_destroy(nautilus_context* c){delete c;}
nautilus_error nautilus_submit_input(nautilus_context* c,int32_t walk,int32_t steer,uint32_t flags,uint32_t action){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{return c->universe?c->universe->submit_input(walk,steer,flags,action):c->active()->submit_input(walk,steer,flags,action);});
}
nautilus_error nautilus_update(nautilus_context* c,double elapsed_ms,uint32_t* steps){
    if(!c||!steps||!std::isfinite(elapsed_ms)||elapsed_ms<0)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*steps=c->universe?c->universe->update(elapsed_ms):c->active()->update(elapsed_ms);if(*steps)c->legacy_allowed=false;return NAUTILUS_OK;});
}
nautilus_error nautilus_pause(nautilus_context* c){
    if(!c)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{c->active()->pause();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_snapshot(const nautilus_context* c,nautilus_snapshot* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->snapshot();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_bushes(const nautilus_context* c,nautilus_bush* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto b=c->active()->bushes();if(b.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        if(!b.empty())std::copy(b.begin(),b.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_read_events(nautilus_context* c,nautilus_event* out,uint32_t capacity,uint32_t* written){
    if(!c||!written||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*written=capacity?c->active()->read_events({out,capacity}):0;return NAUTILUS_OK;});
}
nautilus_error nautilus_save(const nautilus_context* c,nautilus_save_header* out,nautilus_bush* bushes,uint32_t capacity){
    if(!c||!out||(capacity&&!bushes))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto b=c->active()->bushes();if(b.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        const auto s=c->active()->save();if(!b.empty())std::copy(b.begin(),b.end(),bushes);*out=s;return NAUTILUS_OK;});
}
nautilus_error nautilus_restore(nautilus_context* c,const nautilus_save_header* s,const nautilus_bush* b,uint32_t count){
    if(!c||!s||!b||!count)return NAUTILUS_INVALID_ARGUMENT;
    if(!c->can_restore_legacy()||c->style!=NAUTILUS_LEGACY||count>4096||s->bush_count!=count)return NAUTILUS_INVALID_SAVE;
    return guard([&]{
        auto next=std::make_unique<nautilus::Game>(c->root,c->seed,c->player_id,c->planet_id);
        if(!next->restore_initial(*s,{b,count}))return NAUTILUS_INVALID_SAVE;
        c->install(std::move(next));return NAUTILUS_OK;
    });
}
nautilus_error nautilus_get_shop(const nautilus_context* c,nautilus_shop_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->shop();return NAUTILUS_OK;});
}
nautilus_error nautilus_save_v2(const nautilus_context* c,nautilus_save_v2_header* out,nautilus_bush* b,uint32_t capacity){
    if(!c||!out||(capacity&&!b))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto bushes=c->active()->bushes();if(bushes.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        const auto s=c->active()->save_v2();if(!bushes.empty())std::copy(bushes.begin(),bushes.end(),b);*out=s;return NAUTILUS_OK;});
}
nautilus_error nautilus_restore_v2(nautilus_context* c,const nautilus_save_v2_header* s,const nautilus_bush* b,uint32_t count){
    if(!c||!s||!b||!count)return NAUTILUS_INVALID_ARGUMENT;
    if(!c->can_restore_legacy()||c->style!=NAUTILUS_LEGACY||count>4096||s->base.bush_count!=count||s->base.version!=2)return NAUTILUS_INVALID_SAVE;
    return guard([&]{
        auto next=std::make_unique<nautilus::Game>(c->root,c->seed,c->player_id,c->planet_id);
        auto base=s->base;base.version=1;
        if(!next->restore_initial(base,{b,count})||!next->restore_shop(*s))return NAUTILUS_INVALID_SAVE;
        c->install(std::move(next));return NAUTILUS_OK;
    });
}
nautilus_error nautilus_get_home(const nautilus_context* c,nautilus_home_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->home_state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_buildings(const nautilus_context* c,nautilus_building* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto rows=c->active()->buildings();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        if(!rows.empty())std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_save_v3(const nautilus_context* c,nautilus_save_v3_header* out,nautilus_bush* b,uint32_t bc,nautilus_building* buildings,uint32_t nc){
    if(!c||!out||(bc&&!b)||(nc&&!buildings))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        const auto bushes=c->active()->bushes();const auto rows=c->active()->buildings();
        if(bushes.size()>bc||rows.size()>nc)return NAUTILUS_BUFFER_TOO_SMALL;
        const auto s=c->active()->save_v3();std::copy(bushes.begin(),bushes.end(),b);
        if(!rows.empty())std::copy(rows.begin(),rows.end(),buildings);*out=s;return NAUTILUS_OK;
    });
}
nautilus_error nautilus_restore_v3(nautilus_context* c,const nautilus_save_v3_header* s,const nautilus_bush* b,uint32_t bc,const nautilus_building* buildings,uint32_t nc){
    if(!c||!s||!b||!bc||(nc&&!buildings))return NAUTILUS_INVALID_ARGUMENT;
    if(!c->can_restore_legacy()||c->style!=NAUTILUS_LEGACY||bc>4096||nc>128||s->base.base.bush_count!=bc||s->building_count!=nc||s->base.base.version!=3)return NAUTILUS_INVALID_SAVE;
    return guard([&]{
        auto next=std::make_unique<nautilus::Game>(c->root,c->seed,c->player_id,c->planet_id);
        auto v2=s->base;v2.base.version=2;auto v1=v2.base;v1.version=1;
        if(!next->restore_initial(v1,{b,bc})||!next->restore_shop(v2)||
           !next->restore_home(*s,nc?std::span<const nautilus_building>(buildings,nc):std::span<const nautilus_building>{}))
            return NAUTILUS_INVALID_SAVE;
        c->install(std::move(next));return NAUTILUS_OK;
    });
}
nautilus_error nautilus_get_planet(const nautilus_context* c,nautilus_planet_state* out){
    if(!c||!out)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{*out=c->active()->planet_state();return NAUTILUS_OK;});
}
nautilus_error nautilus_get_terrain(const nautilus_context* c,nautilus_terrain_sample* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{auto rows=c->active()->terrain();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_get_resources(const nautilus_context* c,nautilus_resource* out,uint32_t capacity){
    if(!c||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{auto rows=c->active()->resources();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
        std::copy(rows.begin(),rows.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_save_v4(const nautilus_context* c,nautilus_save_v4_header* out,nautilus_bush* b,uint32_t bc,nautilus_building* buildings,uint32_t nc){
    if(!c||!out||(bc&&!b)||(nc&&!buildings))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{
        const auto bushes=c->active()->bushes();const auto rows=c->active()->buildings();
        if(bushes.size()>bc||rows.size()>nc)return NAUTILUS_BUFFER_TOO_SMALL;
        const auto s=c->active()->save_v4();std::copy(bushes.begin(),bushes.end(),b);
        if(!rows.empty())std::copy(rows.begin(),rows.end(),buildings);*out=s;return NAUTILUS_OK;
    });
}
nautilus_error nautilus_restore_v4(nautilus_context* c,const nautilus_save_v4_header* s,const nautilus_bush* b,uint32_t bc,const nautilus_building* buildings,uint32_t nc){
    if(!c||!s||!b||!bc||(nc&&!buildings))return NAUTILUS_INVALID_ARGUMENT;
    if(!c->can_restore_legacy()||bc>4096||nc>128||s->base.base.base.bush_count!=bc||s->base.building_count!=nc||
       s->base.base.base.version!=4||s->style!=c->style||s->seed!=c->seed)return NAUTILUS_INVALID_SAVE;
    return guard([&]{
        auto next=std::make_unique<nautilus::Game>(c->root,c->seed,c->player_id,c->planet_id,c->style);
        auto v3=s->base;v3.base.base.version=3;auto v2=v3.base;v2.base.version=2;auto v1=v2.base;v1.version=1;
        if(!next->restore_initial(v1,{b,bc})||!next->restore_shop(v2)||
           !next->restore_home(v3,nc?std::span<const nautilus_building>(buildings,nc):std::span<const nautilus_building>{})||
           !next->restore_planet(*s))return NAUTILUS_INVALID_SAVE;
        c->install(std::move(next));return NAUTILUS_OK;
    });
}
nautilus_error nautilus_create_universe(const char* root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,nautilus_context** out){
    if(!root||!*root||!out||!player_id||!planet_id||style>NAUTILUS_SNOW)return NAUTILUS_INVALID_ARGUMENT;
    try{
        auto c=std::make_unique<nautilus_context>();c->root=std::filesystem::u8path(root);c->seed=seed;c->style=style;
        c->player_id=player_id;c->planet_id=planet_id;c->universe=std::make_unique<nautilus::Universe>(c->root,seed,player_id,planet_id,style);
        *out=c.release();return NAUTILUS_OK;
    }catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_CONFIG_ERROR;}
}
nautilus_error nautilus_get_universe(const nautilus_context* c,nautilus_universe_state* out){
    if(!c||!c->universe||!out)return NAUTILUS_INVALID_ARGUMENT;*out=c->universe->state();return NAUTILUS_OK;
}
nautilus_error nautilus_get_planets(const nautilus_context* c,nautilus_planet_record* out,uint32_t capacity){
    if(!c||!c->universe||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    const auto rows=c->universe->planets();if(rows.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;
    for(size_t i=0;i<rows.size();++i)out[i]=rows[i].data;return NAUTILUS_OK;
}
nautilus_error nautilus_get_weather(const nautilus_context* c,uint64_t id,nautilus_weather_state* out){
    if(!c||!c->universe||!out)return NAUTILUS_INVALID_ARGUMENT;
    return c->universe->get_weather(id,*out)?NAUTILUS_OK:NAUTILUS_UNKNOWN_PLANET;
}
nautilus_error nautilus_travel(nautilus_context* c,uint64_t id,uint32_t action){
    if(!c||!c->universe)return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{auto e=c->universe->travel(id,action);if(e==NAUTILUS_OK)c->legacy_allowed=false;return e;});
}
nautilus_error nautilus_save_universe(const nautilus_context* c,char* out,uint32_t capacity,uint32_t* written){
    if(!c||!c->universe||!written||(capacity&&!out))return NAUTILUS_INVALID_ARGUMENT;
    return guard([&]{const auto data=c->universe->save();if(data.size()>8*1024*1024)return NAUTILUS_BUFFER_TOO_SMALL;
        *written=static_cast<uint32_t>(data.size());if(!out)return NAUTILUS_OK;
        if(data.size()>capacity)return NAUTILUS_BUFFER_TOO_SMALL;std::copy(data.begin(),data.end(),out);return NAUTILUS_OK;});
}
nautilus_error nautilus_restore_universe(nautilus_context* c,const char* data,uint32_t size){
    if(!c||!c->universe||!data||!size)return NAUTILUS_INVALID_ARGUMENT;
    try{auto next=nautilus::Universe::restore(c->root,{data,size});c->universe=std::move(next);c->legacy_allowed=false;return NAUTILUS_OK;}
    catch(const std::bad_alloc&){return NAUTILUS_INTERNAL_ERROR;}catch(...){return NAUTILUS_INVALID_SAVE;}
}
}
