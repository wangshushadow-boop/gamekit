#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"

namespace nautilus {
bool GameHost::grant_item(const Binding& b,std::string_view definition,uint32_t count){
    return current(b)&&idle()&&runtime(b.address.instance_id).domain_.grant_item(b.character_id,definition,count);
}
bool GameHost::grant_gold(const Binding& b,uint64_t count){
    return current(b)&&idle()&&runtime(b.address.instance_id).domain_.grant_gold(b.character_id,count);
}
bool GameHost::set_health(const Binding& b,EntityId id,double hp){
    const auto target=entity(id);
    if(!current(b)||!idle()||!target||target->instance_id!=b.address.instance_id||
       (target->kind==EntityKind::character&&id!=character_entity(b.character_id)))return false;
    return runtime(b.address.instance_id).domain_.set_health(id,hp);
}
bool GameHost::reset_quests(const Binding& b){
    if(!current(b)||!idle())return false;
    auto& character=*runtime(b.address.instance_id).domain_.find(b.character_id);
    // 图鉴是探索任务的进度来源。清空时一并重置补发缓存，已入包的奖励保留。
    if(!character.collection.restore({0,collection_entries}))return false;
    character.quest_rewards.clear();
    character.checked_discoveries=UINT64_MAX;
    character.blocked_bag_revision.reset();
    return true;
}
bool GameHost::relocate_player(const Binding& b,Vec3 position){
    if(!current(b)||!idle())return false;
    auto& scene=runtime(b.address.instance_id);
    if(!scene.relocate_character(b.character_id,position))return false;
    scene.discard(b.session);
    return true;
}
bool GameHost::advance_time(uint64_t tick){
    // 资产日志、休眠进度均按世界时钟记录。禁止回拨，预留后续固定步的安全范围。
    if(!idle()||tick<tick_||tick>9007199254740991ULL/2)return false;
    tick_=tick;
    advance_services();
    scenes_.for_each_active([&](uint64_t id){
        if(runtime(id).kind()!=SceneKind::surface)return;
        surface_scene(id).set_time(tick);
        services_->collect_encounters({directory_.mounts().at(id).universe_id,id});
    });
    return true;
}
}
