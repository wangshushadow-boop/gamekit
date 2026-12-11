#include "nautilus/game_host.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <stdexcept>
#include <unordered_set>

namespace nautilus {
GameHost::GameHost(const std::filesystem::path& root)
    :root_(root),rules_(load_universe_config(root/"templates/universe.yaml")),domain_(std::make_shared<CharacterDomain>(root)){
    for(size_t i=0;i<climates_.size();++i)climates_[i]=load_planet_climate(root,static_cast<uint32_t>(i)+NAUTILUS_FOREST);
}
namespace {
template<class Map> uint64_t next_id(const Map& values,uint64_t first=1){
    while(values.contains(first)&&first<9007199254740991ULL)++first;
    if(values.contains(first)||!first||first>9007199254740991ULL)throw std::overflow_error("实体编号耗尽");
    return first;
}
void ensure(bool ok){if(!ok)throw std::runtime_error("实体或关系创建失败");}
}
std::unique_ptr<GameHost> GameHost::create_local(const std::filesystem::path& root,uint32_t seed,uint64_t player_id,uint64_t planet_id,uint32_t style,bool starter_kit){
    // 本地玩法是显式组合预设，宿主构造不创建任何实体。
    auto host=std::make_unique<GameHost>(root);
    host->bootstrap_world(seed,planet_id,style);
    ensure(host->create_player(player_id));ensure(host->create_character(player_id,nullptr,false));
    ensure(host->assign_character_owner(player_id,player_id));
    if(starter_kit)ensure(host->domain_->grant_starter_items(host->domain_->find(player_id)->actor));
    if(host->rules_.config().auto_claim_spawn)host->claim_planet(player_id,planet_id);
    const auto universe=host->rules_.config().universe_id;
    host->local_=host->attach_player(player_id,player_id,{universe,host->directory_.landing_scene(universe,planet_id)});
    ensure(host->local_.has_value());
    host->game().bind_local(host->local_->session);
    return host;
}
bool GameHost::create_universe(uint64_t id,uint64_t seed){return directory_.add(UniverseRecord{id,seed});}
bool GameHost::create_planet(PlanetRecord v){return directory_.add(v);}
bool GameHost::create_scene(SceneRecord v){return directory_.add(std::move(v));}
bool GameHost::create_player(uint64_t id,std::string key){
    return (key.empty()||valid_character_key(key))&&directory_.add(PlayerRecord{id,std::move(key)});
}
bool GameHost::create_character(uint64_t id,const CharacterData* saved,bool starter){
    if(!directory_.add(CharacterRecord{id}))return false;
    try{if(domain_->create(id,saved,starter))return true;}
    catch(...){directory_.remove_character(id);throw;}
    directory_.remove_character(id);return false;
}
bool GameHost::assign_character_owner(uint64_t player,uint64_t character){return directory_.assign_character_owner(character,player);}
bool GameHost::unassign_character_owner(uint64_t character){
    for(const auto& [player,binding]:online_)if(binding.character_id==character)return false;
    return directory_.unassign_character_owner(character);
}
bool GameHost::place_planet(uint64_t planet,PlanetPlacement at){
    return rules_.can_place_planet(directory_,planet,at)&&directory_.place_planet(planet,at);
}
bool GameHost::unplace_planet(uint64_t planet){return directory_.unplace_planet(planet);}
bool GameHost::mount_scene(uint64_t scene,SceneMount mount){
    if(!directory_.mount(scene,mount))return false;
    try{
        const auto& record=directory_.scenes().at(scene);
        const SceneAddress address{mount.universe_id,scene};
        if(record.kind==SceneKind::surface&&record.progress&&!build_scene(address,true)){
            directory_.unmount(scene);return false;
        }
        if(record.activity==SceneActivity::always&&!activate_scene(address)){
            directory_.unmount(scene);return false;
        }
    }catch(...){directory_.unmount(scene);throw;}
    return true;
}
bool GameHost::unmount_scene(uint64_t id){
    if(!directory_.mounts().contains(id))return false;
    if(scenes_.contains(id)&&!deactivate_scene(id))return false;
    for(const auto& [u,s]:directory_.spawns())if(s==id){directory_.clear_spawn(u);break;}
    std::erase_if(locations_,[&](const auto& row){return row.second.address.scene_id==id;});
    return directory_.unmount(id);
}
bool GameHost::destroy_scene(uint64_t id){
    if(directory_.mounts().contains(id)||scenes_.contains(id))return false;
    return directory_.remove_scene(id);
}
bool GameHost::destroy_character(uint64_t id){
    if(!directory_.characters().contains(id)||residences_.contains(id)||directory_.character_owner(id))return false;
    if(!domain_->destroy(id))return false;
    locations_.erase(id);return directory_.remove_character(id);
}
void GameHost::refresh_owner(uint64_t planet){
    for(const auto& [id,m]:directory_.mounts())if(m.planet_id==planet)
        if(const auto it=scenes_.find(id);it!=scenes_.end())it->second->set_planet_owner(directory_.owner(planet));
}
bool GameHost::claim_planet(uint64_t player,uint64_t planet){
    const auto old=rules_.plan_claim(directory_,player,planet);
    if(!old)return false;
    if(directory_.owner(planet)==player)return directory_.set_home(player,planet);
    if(!directory_.own_planet(planet,player))return false;
    try{if(!directory_.set_home(player,planet)){directory_.release_planet(planet);return false;}}
    catch(...){directory_.release_planet(planet);throw;}
    if(*old){directory_.release_planet(*old);refresh_owner(*old);}
    refresh_owner(planet);return true;
}
bool GameHost::abandon_planet(uint64_t player,uint64_t planet){
    if(!rules_.can_abandon(directory_,player,planet)||!directory_.release_planet(planet))return false;
    refresh_owner(planet);return true;
}
bool GameHost::transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
    if(!rules_.can_transfer(directory_,planet,from,to)||!directory_.transfer_planet(planet,from,to))return false;
    refresh_owner(planet);return true;
}
void GameHost::bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t style){
    const auto universe=rules_.config().universe_id;
    ensure(create_universe(universe,rules_.config().seed));
    ensure(create_planet({planet_id,seed,style}));ensure(place_planet(planet_id,{universe,0,0,0}));
    const auto scene=next_id(directory_.scenes());
    ensure(create_scene({scene}));ensure(mount_scene(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    rules_.populate(directory_,universe);
}
nautilus_error GameHost::enable_planet_physics(){
#ifdef NAUTILUS_PLANET_PHYSICS
    if(!physical_)for(auto& [id,scene]:scenes_)scene->enable_planet_physics();
    physical_=true;
    return NAUTILUS_OK;
#else
    return NAUTILUS_DENIED;
#endif
}
void GameHost::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    if(path=="templates/universe.yaml"){
        const auto next=load_universe_config(root/path);
        for(const auto& [player,record]:directory_.players())
            if(directory_.owned_count(player)>next.max_owned_planets)throw std::runtime_error("现有星球归属超过新规则上限");
        const GameRules candidate(next);
        for(const auto& [player,binding]:online_)if(!candidate.can_control(directory_,player,binding.character_id))
            throw std::runtime_error("已有角色控制关系与新规则不相容");
        if(!validate_only){
            rules_.replace(next);
            for(auto& [id,scene]:scenes_)scene->set_facility_access(next.facility_access);
        }
        return;
    }
    if(path=="world.yaml"||path=="templates/combat/actors.yaml"){
        auto next=generation_defaults_;
        if(path=="world.yaml"){
            const auto docs=YAML::LoadAllFromFile((root/path).string());
            if(docs.size()!=1)throw std::runtime_error("世界配置格式错误");
            const auto yaml=YAML::Dump(docs[0]);
            const auto selected=planet_world_settings(root/path);
            for(auto& defaults:next)defaults.world=selected;
            Game candidate(root,42,1,NAUTILUS_FOREST,next[0],std::make_shared<CharacterDomain>(root,next[0].world));
            for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),true);
            if(!validate_only)for(auto& [id,live]:scenes_)live->apply_tuning(NAUTILUS_TUNING_WORLD,yaml.c_str(),false);
        }else{
            const auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            for(auto& defaults:next)defaults.actors=yaml;
            Game candidate(root,42,1,NAUTILUS_FOREST,next[0],std::make_shared<CharacterDomain>(root,next[0].world));
        }
        if(!validate_only){
            if(path=="world.yaml")domain_->set_creation_profile(load_config(root/path));
            generation_defaults_=std::move(next);root_=root;
        }
        return;
    }
    constexpr const char* styles[]={"forest","ocean","desert","snow"};
    for(uint32_t i=0;i<climates_.size();++i){
        if(path=="templates/planet/"+std::string(styles[i])+".yaml"){
            auto yaml=YAML::Dump(YAML::LoadFile((root/path).string()));
            auto next=generation_defaults_[i];next.terrain=yaml;
            Game candidate(root,42,1,i+NAUTILUS_FOREST,next,std::make_shared<CharacterDomain>(root,next.world));
            if(!validate_only)generation_defaults_[i]=std::move(next);
            return;
        }
        if(path!="templates/climate/"+std::string(styles[i])+".yaml")continue;
        auto next=load_planet_climate(root,i+NAUTILUS_FOREST);
        if(!validate_only){
            for(auto& [id,live]:scenes_)if(directory_.planets().at(directory_.mounts().at(id).planet_id).style==i+NAUTILUS_FOREST)live->set_climate(next);
            climates_[i]=std::move(next);root_=root;
        }
        return;
    }
    const auto parent=std::filesystem::path(path).parent_path();
    if(parent=="templates/character"||parent=="templates/inventory"||parent=="templates/equipment"||path=="templates/economy/shop.yaml"){
        // 共享模板只更新一次，并校验未挂载角色和休眠世界，不依赖在线场景。
        auto persisted=save();
        try{GameHost::restore(root,persisted,false);}
        catch(const std::exception&){throw std::runtime_error("此修改与现有角色或世界资产不相容");}
        domain_->apply_rules(root,path,true);
        if(!validate_only){domain_->apply_rules(root,path,false);root_=root;}
        return;
    }
    auto next_root=root;
    if(path=="templates/combat/actions.yaml"||path=="templates/combat/weapons.yaml"||path=="templates/combat/geometry.yaml"){
        const auto docs=YAML::LoadAllFromFile((root/path).string());
        if(docs.size()!=1)throw std::runtime_error("需要一个战斗配置文档");
        const auto domain=path=="templates/combat/actions.yaml"?NAUTILUS_TUNING_ACTIONS:
            path=="templates/combat/weapons.yaml"?NAUTILUS_TUNING_WEAPONS:NAUTILUS_TUNING_GEOMETRY;
        const auto yaml=YAML::Dump(docs.front());
        for(auto& [id,live]:scenes_)live->apply_tuning(domain,yaml.c_str(),true);
        if(!validate_only)for(auto& [id,live]:scenes_)live->apply_tuning(domain,yaml.c_str(),false);
    }else{
        for(auto& [id,live]:scenes_)live->apply_rules(root,path,true);
        if(!validate_only)for(auto& [id,live]:scenes_)live->apply_rules(root,path,false);
    }
    if(!validate_only)root_.swap(next_root);
}
std::vector<PlanetEntry> GameHost::planets(uint64_t universe)const{
    if(!universe)universe=universe_id();
    std::vector<PlanetEntry> rows;
    for(const auto& [id,at]:directory_.placements())if(at.universe_id==universe){
        const auto& p=directory_.planets().at(id);const auto owner=directory_.owner(id);
        const auto status=p.public_access?NAUTILUS_PUBLIC:owner?NAUTILUS_PRIVATE:p.abandoned?NAUTILUS_ABANDONED:NAUTILUS_UNCLAIMED;
        rows.push_back({{id,owner,at.x,at.y,at.z,p.style,p.seed,static_cast<uint32_t>(status),0},directory_.landing_scene(universe,id)});
    }
    return rows;
}
nautilus_universe_state GameHost::state()const{
    return {local_?local_->player_id:0,local_?directory_.home(local_->player_id):0,
        local_?directory_.mounts().at(local_->address.scene_id).planet_id:0,tick_,static_cast<uint32_t>(planets().size()),0};
}
bool GameHost::get_weather(uint64_t id,nautilus_weather_state& out)const noexcept{
    const auto it=directory_.planets().find(id);if(it==directory_.planets().end())return false;
    const auto& p=it->second;out=weather_at(climates_[p.style-NAUTILUS_FOREST],p.seed,id,tick_).state;return true;
}
nautilus_error GameHost::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return local_?game().submit_input(walk,steer,flags,action,locked_id):NAUTILUS_DENIED;
}
uint32_t GameHost::update(double elapsed_ms){
    if(!local_)return 0;
    const auto steps=game().update(elapsed_ms);tick_+=steps;
    for(auto& [id,live]:scenes_)if(id!=local_->address.scene_id)live->update(steps*20.);
    return steps;
}
std::unique_ptr<Game> GameHost::build_scene(SceneAddress address,bool validate_only)const{
    if(!directory_.valid_address(address))return {};
    const auto& s=directory_.scenes().at(address.scene_id);
    const auto& mount=directory_.mounts().at(address.scene_id);
    // 场景类型独立；当前只装配已实现的星球地表规则，不用假星球模拟太空。
    if(s.kind!=SceneKind::surface||!mount.planet_id)return {};
    const auto& p=directory_.planets().at(mount.planet_id);
    const auto generation=s.progress||s.generation!=PlanetGeneration{}?s.generation:generation_defaults_[p.style-NAUTILUS_FOREST];
    auto next=std::make_unique<Game>(root_,p.seed,p.id,p.style,generation,validate_only?std::make_shared<CharacterDomain>(root_,generation.world):domain_);
    if(s.progress){
        auto progress=*s.progress;
        if(progress.saved_tick>tick_)throw std::runtime_error("场景时间超前");
        if(!validate_only){
            const auto elapsed=double(tick_-progress.saved_tick)*.02;
            for(auto& b:progress.bushes)b.ready=std::max(0.,b.ready-elapsed);
            for(auto& ready:progress.resource_ready)ready=std::max(0.,ready-elapsed);
        }
        if(!next->restore_planet(progress))throw std::runtime_error("场景状态恢复失败");
    }
#ifdef NAUTILUS_PLANET_PHYSICS
    if(physical_&&!validate_only)next->enable_planet_physics();
#endif
    next->set_planet_owner(directory_.owner(p.id));
    next->set_facility_access(rules_.config().facility_access);
    next->set_climate(climates_.at(p.style-NAUTILUS_FOREST));next->set_time(tick_);
    if(!validate_only&&host_sampler_){next->set_pose_sampler(host_sampler_,host_sampler_user_);next->validate_pose_sampler();}
    return next;
}
bool GameHost::activate_scene(SceneAddress address){
    if(!directory_.valid_address(address))return false;
    if(scenes_.contains(address.scene_id))return true;
    auto next=build_scene(address);
    if(!next)return false;
    const auto& record=directory_.scenes().at(address.scene_id);
    const auto planet=directory_.mounts().at(address.scene_id).planet_id;
    const auto generation=record.progress||record.generation!=PlanetGeneration{}?record.generation:generation_defaults_[directory_.planets().at(planet).style-NAUTILUS_FOREST];
    scenes_.emplace(address.scene_id,std::move(next));
    directory_.activate_scene(address.scene_id,generation);
    return true;
}
bool GameHost::deactivate_scene(uint64_t id){
    const auto it=scenes_.find(id);if(it==scenes_.end()||it->second->has_residents())return false;
    directory_.save_scene(id,it->second->capture_planet(tick_));
    scenes_.erase(it);return true;
}
void GameHost::sleep_if_idle(uint64_t id){
    if(scenes_.contains(id)&&rules_.should_sleep(directory_.scenes().at(id).activity,scenes_.at(id)->has_residents())){
        // 休眠是优化；快照分配失败时保留活动实例及权威数据。
        try{deactivate_scene(id);}catch(...){}
    }
}
bool GameHost::set_scene_activity(uint64_t id,SceneActivity activity){
    if(!directory_.scenes().contains(id)||activity>SceneActivity::always)return false;
    if(activity==SceneActivity::always){
        const auto it=directory_.mounts().find(id);
        if(it!=directory_.mounts().end()&&!activate_scene({it->second.universe_id,id}))return false;
    }
    directory_.set_activity(id,activity);
    if(activity==SceneActivity::on_demand)sleep_if_idle(id);
    return true;
}
void GameHost::start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user){
    if(local_)throw std::logic_error("本地视图不能作为权威宿主");
    root_=root;host_sampler_=sampler;host_sampler_user_=user;
    // 可选出生场景的动作资源必须在开放连接前验证，无需创建玩家。
    if(sampler)if(const auto address=rules_.choose_spawn(directory_)){
        auto candidate=build_scene(*address,true);
        if(!candidate)throw std::runtime_error("出生场景无法装配");
        candidate->set_pose_sampler(sampler,user);candidate->validate_pose_sampler();
    }
    for(auto& [id,live]:scenes_){live->set_pose_sampler(sampler,user);live->validate_pose_sampler();}
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always)
        ensure(activate_scene({mount.universe_id,id}));
}
std::optional<CharacterLocation> GameHost::character_location(uint64_t id)const{
    const auto resident=residences_.find(id);
    if(resident!=residences_.end())
        return CharacterLocation{resident->second,scenes_.at(resident->second.scene_id)->character_pose(id)};
    const auto it=locations_.find(id);return it==locations_.end()?std::nullopt:std::optional<CharacterLocation>{it->second};
}
bool GameHost::place_character(uint64_t character,SceneAddress address,const std::optional<ScenePose>& pose,ControllerKind kind){
    if(!directory_.characters().contains(character)||residences_.contains(character)||kind==ControllerKind::player||!directory_.valid_address(address))return false;
    if(!activate_scene(address))return false;
    auto [it,inserted]=residences_.emplace(character,address);
    if(!inserted)return false;
    try{
        if(scene(address.scene_id).mount_character(character,pose,kind)){locations_.erase(character);return true;}
    }catch(...){residences_.erase(it);sleep_if_idle(address.scene_id);throw;}
    residences_.erase(it);sleep_if_idle(address.scene_id);return false;
}
bool GameHost::remove_character_from_scene(uint64_t character){
    const auto it=residences_.find(character);if(it==residences_.end())return false;
    auto& active=scene(it->second.scene_id);
    if(active.character_controller(character)==ControllerKind::player)return false;
    const auto address=it->second;
    locations_.insert_or_assign(character,CharacterLocation{address,active.character_pose(character)});
    if(!active.unmount_character(character)){locations_.erase(character);return false;}
    residences_.erase(it);sleep_if_idle(address.scene_id);return true;
}
bool GameHost::set_character_controller(uint64_t character,ControllerKind kind){
    const auto it=residences_.find(character);
    return it!=residences_.end()&&scene(it->second.scene_id).set_controller(character,kind);
}
std::optional<GameHost::Binding> GameHost::control_character(uint64_t player,uint64_t character){
    const auto at=residences_.find(character);
    if(!rules_.can_control(directory_,player,character)||at==residences_.end()||online_.contains(player))return {};
    auto [entry,inserted]=online_.emplace(player,Binding{at->second,0,player,character});
    if(!inserted)return {};
    uint64_t session=0;
    try{session=scene(at->second.scene_id).take_control(character,player);}
    catch(...){online_.erase(entry);throw;}
    if(!session){online_.erase(entry);return {};}
    entry->second.session=session;return entry->second;
}
bool GameHost::release_player_control(uint64_t player,ControllerKind next){
    const auto it=online_.find(player);if(it==online_.end())return false;
    const auto binding=it->second;
    if(!scene(binding.address.scene_id).release_control(binding.session,next))return false;
    online_.erase(it);
    if(local_&&local_->player_id==player)local_.reset();
    return true;
}
std::optional<GameHost::Binding> GameHost::attach_player(uint64_t player,uint64_t character,SceneAddress address){
    if(!rules_.can_control(directory_,player,character)||online_.contains(player)||!directory_.valid_address(address))return {};
    const auto resident=residences_.find(character);
    if(resident!=residences_.end())return resident->second==address?control_character(player,character):std::nullopt;
    const auto location=character_location(character);
    const auto pose=location&&location->address==address?std::optional<ScenePose>{location->placement}:std::nullopt;
    if(!place_character(character,address,pose))return {};
    try{if(auto binding=control_character(player,character))return binding;}
    catch(...){remove_character_from_scene(character);throw;}
    remove_character_from_scene(character);return {};
}
uint64_t GameHost::identify_player(const std::string& key){
    if(!valid_character_key(key))return 0;
    auto player=directory_.player_for(key);
    if(!player){player=next_id(directory_.players());if(!create_player(player,key))return 0;}
    return player;
}
std::optional<GameHost::Binding> GameHost::connect_player(const std::string& key){
    const auto player=identify_player(key);if(!player)return {};
    if(online_.contains(player))return {};
    auto character=rules_.choose_character(directory_,player);
    if(!character&&!rules_.config().create_character_on_login)return {};
    if(!character){character=next_id(directory_.characters());if(!create_character(character)||!assign_character_owner(player,character))return {};}
    const auto last=character_location(character);
    const auto address=rules_.choose_spawn(directory_,last);
    if(!address)return {}; // 没有出生场景也不销毁已创建的独立玩家/角色
    std::optional<Binding> binding;
    try{binding=attach_player(player,character,*address);}catch(const std::runtime_error&){return {};}
    // 出生时自动认领是可选规则，失败不撤销已提交的角色绑定。
    if(binding&&rules_.config().auto_claim_spawn&&!last&&!directory_.home(player)){
        const auto planet=directory_.mounts().at(address->scene_id).planet_id;
        if(planet&&!directory_.owner(planet))try{claim_planet(player,planet);}catch(const std::exception&){}
    }
    return binding;
}
void GameHost::disconnect_player(uint64_t player){
    const auto it=online_.find(player);if(it==online_.end())return;
    const auto id=it->second.character_id;
    const auto policy=rules_.config().on_disconnect;
    if(release_player_control(player,policy==DisconnectPolicy::ai?ControllerKind::ai:ControllerKind::none)&&policy==DisconnectPolicy::despawn)
        remove_character_from_scene(id);
}
std::optional<GameHost::Binding> GameHost::move_player(uint64_t player,SceneAddress destination){
    const auto it=online_.find(player);
    if(it==online_.end()||!move_character(it->second.character_id,destination))return {};
    return it->second;
}
bool GameHost::move_character(uint64_t character,SceneAddress destination){
    const auto at=residences_.find(character);
    if(at==residences_.end()||!rules_.can_travel(directory_,at->second,destination))return false;
    if(at->second==destination)return true;
    const auto previous=at->second;
    const auto controlled=std::find_if(online_.begin(),online_.end(),[&](const auto& row){return row.second.character_id==character;});
    try{if(!activate_scene(destination))return false;}catch(const std::runtime_error&){return false;}
    std::optional<uint64_t> moved;
    try{moved=scene(previous.scene_id).transfer_character(scene(destination.scene_id),character);}
    catch(const std::exception&){sleep_if_idle(destination.scene_id);return false;}
    if(!moved){sleep_if_idle(destination.scene_id);return false;}
    at->second=destination;
    if(controlled!=online_.end()){
        auto& binding=controlled->second;binding.address=destination;binding.session=*moved;
        if(local_&&local_->player_id==binding.player_id){local_=binding;scene(destination.scene_id).bind_local(*moved);}
    }
    sleep_if_idle(previous.scene_id);return true;
}
std::optional<GameHost::Binding> GameHost::visit_planet(uint64_t player,uint64_t universe,uint64_t planet){
    const auto scene=directory_.landing_scene(universe,planet);
    return scene?move_player(player,{universe,scene}):std::nullopt;
}
bool GameHost::step_host(){
    ++tick_;
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always&&!scenes_.contains(id))
        activate_scene({mount.universe_id,id});
    for(auto& [id,instance]:scenes_)instance->update(20);
    return !scenes_.empty();
}
nautilus_error GameHost::travel(uint64_t planet,uint32_t action){
    if(!local_)return NAUTILUS_DENIED;
    if(action>NAUTILUS_ABANDON)return NAUTILUS_INVALID_ARGUMENT;
    const auto player=local_->player_id,universe=local_->address.universe_id;
    if(!directory_.planets().contains(planet))return NAUTILUS_UNKNOWN_PLANET;
    if(action==NAUTILUS_ABANDON)return abandon_planet(player,planet)?NAUTILUS_OK:NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!rules_.plan_claim(directory_,player,planet))return NAUTILUS_DENIED;
    if(!visit_planet(player,universe,planet))return NAUTILUS_DENIED;
    if(action==NAUTILUS_RELOCATE&&!claim_planet(player,planet))return NAUTILUS_DENIED;
    return NAUTILUS_OK;
}
}
