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
    :root_(root),rules_(load_universe_config(root/"templates/universe.yaml")),domain_(std::make_shared<CharacterDomain>(root)),composer_(root){
    // 世界身份用于重连和待提交操作隔离，不承担登录认证。
    std::random_device random;constexpr char hex[]="0123456789abcdef";world_identity_.reserve(32);
    for(int i=0;i<16;++i){const auto byte=random()&255;world_identity_.push_back(hex[byte>>4]);world_identity_.push_back(hex[byte&15]);}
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
    if(starter_kit)ensure(host->grant_starter_items(player_id));
    if(host->rules_.config().auto_claim_spawn)host->claim_planet(player_id,planet_id);
    const auto universe=host->rules_.config().universe_id;
    ensure(host->attach_player(player_id,player_id,{universe,host->directory_.landing_scene(universe,planet_id)}).has_value());
    ensure(host->select_local_view(player_id));
    return host;
}
bool GameHost::select_local_view(uint64_t player){
    const auto it=online_.find(player);
    if(it==online_.end())return false;
    auto& selected=runtime(it->second.address.scene_id);
    if(selected.kind()!=SceneKind::surface)return false; // 当前本地客户端只实现地表表现
    if(local_&&local_->player_id!=player)runtime(local_->address.scene_id).bind_local(0);
    selected.bind_local(it->second.session);local_=it->second;return true;
}
bool GameHost::grant_starter_items(uint64_t id){
    const auto* character=domain_->find(id);
    return character&&domain_->grant_starter_items(character->actor);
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
        if(const auto* data=std::get_if<SurfaceSceneData>(&record.data);data&&data->progress&&!build_scene(address,true)){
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
nautilus_error GameHost::organization_action(uint64_t player,uint32_t op,uint64_t target,uint32_t rights){
    if(!online_.contains(player))return NAUTILUS_DENIED;
    auto& organizations=domain_->organizations_;
    bool ok=false;
    switch(op){
        case 1:ok=organizations.create(player);break;
        case 2:if(!directory_.players().contains(target))return NAUTILUS_INVALID_ARGUMENT;ok=organizations.invite(player,target);break;
        case 3:ok=organizations.accept(player,target);break;
        case 4:ok=organizations.leave(player);break;
        case 5:ok=organizations.role(player,target,rights);break;
        default:return NAUTILUS_INVALID_ARGUMENT;
    }
    return ok?NAUTILUS_OK:NAUTILUS_DENIED;
}
const GameHost::AssetTransaction* GameHost::asset_receipt(uint64_t player,uint64_t serial)const noexcept{
    const auto it=asset_receipt_index_.find(player);
    if(it==asset_receipt_index_.end()||it->second.empty())return nullptr;
    if(!serial)return &asset_transactions_.at(it->second.rbegin()->second);
    const auto row=it->second.find(serial);return row==it->second.end()?nullptr:&asset_transactions_.at(row->second);
}
std::optional<int32_t> GameHost::transact_asset(uint64_t player,SceneAddress address,uint64_t serial,std::string request,
    const std::function<std::optional<int32_t>()>& execute,bool& committed){
    committed=false;
    const auto binding=online_.find(player);
    if(binding==online_.end()||binding->second.address!=address)return NAUTILUS_DENIED;
    if(!serial||serial>9007199254740991ULL||request.empty()||request.size()>200)return NAUTILUS_INVALID_ARGUMENT;
    const auto* previous=asset_receipt(player);
    const auto high=previous?previous->serial:0;
    if(serial<=high){
        const auto* receipt=asset_receipt(player,serial);
        return receipt&&receipt->address==address&&receipt->request==request?receipt->result:NAUTILUS_STALE_REVISION;
    }
    if(serial!=high+1)return NAUTILUS_STALE_REVISION;
    // 提前分配日志与索引节点；异常终止宿主，不发布半提交状态。
    const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
    if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
    auto& index=asset_receipt_index_[player];
    auto [it,inserted]=asset_transactions_.emplace(id,AssetTransaction{id,player,binding->second.character_id,serial,tick_,address,std::move(request),0});
    if(!inserted)throw std::logic_error("资产事务编号冲突");
    std::optional<int32_t> result;
    try{if(!index.emplace(serial,id).second)throw std::logic_error("资产序号冲突");result=execute();}
    catch(...){index.erase(serial);asset_transactions_.erase(it);throw;}
    if(!result){index.erase(serial);asset_transactions_.erase(it);return std::nullopt;}
    it->second.result=*result;committed=true;return result;
}
bool GameHost::destroy_player(uint64_t id){
    if(online_.contains(id)||organizations().references(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.player==id)return false;
    // 持久资产关系仍引用该玩家时禁止删除身份。
    for(const auto& [scene_id,scene]:directory_.scenes()){
        const auto live=scenes_.find(scene_id);
        const auto data=live==scenes_.end()?scene.data:live->second->capture_data(tick_);
        const auto* surface=std::get_if<SurfaceSceneData>(&data);
        if(!surface||!surface->progress)continue;
        for(const auto& row:surface->progress->building_access)
            if(row.access.owner==id||row.access.grants.contains(id))return false;
        for(const auto& row:surface->progress->facilities)
            for(const auto& job:row.jobs)if(job.initiator==id)return false;
        for(const auto& job:surface->progress->production_history)if(job.initiator==id||job.recipient==id)return false;
    }
    if(!directory_.remove_player(id))return false;
    asset_receipt_index_.erase(id);return true;
}
bool GameHost::destroy_character(uint64_t id){
    if(!directory_.characters().contains(id)||domain_->resident(id)||directory_.character_owner(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.character==id)return false;
    if(!domain_->destroy(id))return false;
    locations_.erase(id);return directory_.remove_character(id);
}
bool GameHost::claim_planet(uint64_t player,uint64_t planet){
    const auto old=rules_.plan_claim(directory_,player,planet);
    if(!old)return false;
    if(directory_.owner(planet)==player)return directory_.set_home(player,planet);
    if(!directory_.own_planet(planet,player))return false;
    try{if(!directory_.set_home(player,planet)){directory_.release_planet(planet);return false;}}
    catch(...){directory_.release_planet(planet);throw;}
    if(*old)directory_.release_planet(*old);
    return true;
}
bool GameHost::abandon_planet(uint64_t player,uint64_t planet){
    if(!rules_.can_abandon(directory_,player,planet)||!directory_.release_planet(planet))return false;
    return true;
}
bool GameHost::transfer_planet(uint64_t planet,uint64_t from,uint64_t to){
    if(!rules_.can_transfer(directory_,planet,from,to)||!directory_.transfer_planet(planet,from,to))return false;
    return true;
}
void GameHost::bootstrap_world(uint32_t seed,uint64_t planet_id,uint32_t style){
    const auto universe=rules_.config().universe_id;
    ensure(create_universe(universe,rules_.config().seed));
    ensure(create_planet({planet_id,seed,style}));ensure(place_planet(planet_id,{universe,0,0,0}));
    const auto scene=next_id(directory_.scenes());
    ensure(create_scene({scene}));ensure(mount_scene(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    rules_.populate(directory_,universe);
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
    composer_.apply_rules(root,path,validate_only,scenes_,directory_);
    if(!validate_only){
        if(path=="world.yaml")domain_->set_creation_profile(load_config(root/path));
        root_=root;
    }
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
    out=composer_.weather(it->second,tick_);return true;
}
nautilus_error GameHost::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return local_?local_surface().submit_input(walk,steer,flags,action,locked_id):NAUTILUS_DENIED;
}
uint32_t GameHost::update(double elapsed_ms){
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always&&!scenes_.contains(id))
        activate_scene({mount.universe_id,id});
    const auto steps=clock_.accumulate(elapsed_ms);
    const SceneFrame frame{elapsed_ms,steps,clock_.backlog(),clock_.dropped()};
    observe_asset_changes([&]{for(auto& [id,instance]:scenes_)instance->advance(frame);});
    tick_+=steps;return steps;
}
void GameHost::observe_asset_changes(const std::function<void()>& execute){
    simulation_transactions_.clear();
    // 与显式命令共用持久日志；回调在变更时解析逻辑角色，避免重生后的运行 ID 失效。
    domain_->inventory_.set_mutation_sink([this](ActorId actor,std::string_view operation,std::string_view definition,uint64_t item,uint32_t quantity){
        for(const auto& [character,state]:domain_->records_)if(state.actor==actor){
            const auto address=domain_->residence(character);if(!address)return;
            const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
            if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
            auto request=std::string(operation)+" "+std::string(definition)+" "+std::to_string(item)+" "+std::to_string(quantity);
            asset_transactions_.emplace(id,AssetTransaction{id,directory_.character_owner(character),character,0,tick_,*address,std::move(request),NAUTILUS_OK});
            simulation_transactions_.push_back(id);return;
        }
    });
    try{execute();}
    catch(...){domain_->inventory_.set_mutation_sink({});throw;}
    domain_->inventory_.set_mutation_sink({});
}
void GameHost::pause_local(){
    if(!local_)return;
    auto& surface=local_surface();
    surface.pause();
    if(scenes_.size()==1&&!surface.multiplayer())clock_.reset();
}
std::unique_ptr<SceneRuntime> GameHost::build_scene(SceneAddress address,bool validate_only)const{
    if(!directory_.valid_address(address))return {};
    const auto& record=directory_.scenes().at(address.scene_id);
    const auto& mount=directory_.mounts().at(address.scene_id);
    const auto planet=directory_.planets().find(mount.planet_id);
    return composer_.compose(root_,record,planet==directory_.planets().end()?nullptr:&planet->second,
        domain_,tick_,validate_only);
}
bool GameHost::activate_scene(SceneAddress address){
    if(!directory_.valid_address(address))return false;
    if(scenes_.contains(address.scene_id))return true;
    auto next=build_scene(address);
    if(!next)return false;
    auto definition=next->definition();
    auto [it,inserted]=scenes_.emplace(address.scene_id,std::move(next));
    if(!inserted)return false;
    try{directory_.set_scene_data(address.scene_id,std::move(definition));}
    catch(...){scenes_.erase(it);throw;}
    return true;
}
bool GameHost::deactivate_scene(uint64_t id){
    const auto it=scenes_.find(id);if(it==scenes_.end()||it->second->has_residents())return false;
    directory_.set_scene_data(id,it->second->capture_data(tick_));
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
    root_=root;composer_.set_sampler(sampler,user);
    if(sampler)if(const auto address=rules_.choose_spawn(directory_)){
        auto candidate=build_scene(*address,true);
        if(!candidate)throw std::runtime_error("出生场景无法装配");
    }
    for(auto& [id,live]:scenes_)composer_.bind_sampler(*live);
    for(const auto& [id,mount]:directory_.mounts())if(directory_.scenes().at(id).activity==SceneActivity::always)
        ensure(activate_scene({mount.universe_id,id}));
}
std::optional<CharacterLocation> GameHost::character_location(uint64_t id)const{
    if(const auto at=domain_->residence(id))return CharacterLocation{*at,runtime(at->scene_id).character_placement(id)};
    const auto it=locations_.find(id);return it==locations_.end()?std::nullopt:std::optional<CharacterLocation>{it->second};
}
bool GameHost::place_character(uint64_t character,SceneAddress address,const std::optional<ScenePlacement>& pose,ControllerKind kind){
    if(!directory_.characters().contains(character)||domain_->resident(character)||kind>ControllerKind::ai||!directory_.valid_address(address))return false;
    if(!activate_scene(address))return false;
    if(!domain_->claim_residence(character,address)){sleep_if_idle(address.scene_id);return false;}
    try{
        if(runtime(address.scene_id).mount_character(character,pose,kind)){locations_.erase(character);return true;}
    }catch(...){domain_->release_residence(character,address);sleep_if_idle(address.scene_id);throw;}
    domain_->release_residence(character,address);sleep_if_idle(address.scene_id);return false;
}
bool GameHost::remove_character_from_scene(uint64_t character){
    const auto at=domain_->residence(character);if(!at)return false;
    auto& active=runtime(at->scene_id);
    if(active.character_controller(character)==ControllerKind::player)return false;
    locations_.insert_or_assign(character,CharacterLocation{*at,active.character_placement(character)});
    if(!active.unmount_character(character)){locations_.erase(character);return false;}
    if(!domain_->release_residence(character,*at))throw std::logic_error("驻留关系不一致");
    sleep_if_idle(at->scene_id);return true;
}
bool GameHost::set_character_controller(uint64_t character,ControllerKind kind){
    const auto at=domain_->residence(character);
    return at&&runtime(at->scene_id).set_controller(character,kind);
}
std::optional<GameHost::Binding> GameHost::control_character(uint64_t player,uint64_t character){
    const auto at=domain_->residence(character);
    if(!rules_.can_control(directory_,player,character)||!at||online_.contains(player))return {};
    auto [entry,inserted]=online_.emplace(player,Binding{*at,0,player,character});
    if(!inserted)return {};
    uint64_t session=0;
    try{session=runtime(at->scene_id).take_control(character,player);}
    catch(...){online_.erase(entry);throw;}
    if(!session){online_.erase(entry);return {};}
    entry->second.session=session;return entry->second;
}
bool GameHost::release_player_control(uint64_t player,ControllerKind next){
    const auto it=online_.find(player);if(it==online_.end())return false;
    const auto binding=it->second;
    if(!runtime(binding.address.scene_id).release_control(binding.session,next))return false;
    online_.erase(it);
    if(local_&&local_->player_id==player)local_.reset();
    return true;
}
std::optional<GameHost::Binding> GameHost::attach_player(uint64_t player,uint64_t character,SceneAddress address){
    if(!rules_.can_control(directory_,player,character)||online_.contains(player)||!directory_.valid_address(address))return {};
    if(const auto at=domain_->residence(character))return *at==address?control_character(player,character):std::nullopt;
    const auto location=character_location(character);
    const auto pose=location&&location->address==address?std::optional<ScenePlacement>{location->placement}:std::nullopt;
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
    const auto previous=domain_->residence(character);
    if(!previous||!rules_.can_travel(directory_,*previous,destination))return false;
    if(*previous==destination)return true;
    auto& source=runtime(previous->scene_id);
    const auto kind=source.character_controller(character);
    const auto controlled=std::find_if(online_.begin(),online_.end(),[&](const auto& row){return row.second.character_id==character;});
    const bool player_control=controlled!=online_.end();
    if(player_control!=(kind==ControllerKind::player)||(player_control&&controlled->second.address!=*previous))
        throw std::logic_error("控制关系不一致");
    try{if(!activate_scene(destination))return false;}catch(const std::runtime_error&){return false;}
    auto& target=runtime(destination.scene_id);
    uint64_t session=0;
    bool prepared=false;
    // 同一模拟线程内准备目的地运行壳和会话，失败保持来源的全部关系。
    auto rollback=[&]{if(prepared)target.unmount_character(character);sleep_if_idle(destination.scene_id);};
    try{
        prepared=target.mount_character(character,{},player_control?ControllerKind::none:kind);
        if(!prepared){rollback();return false;}
        if(player_control&&!(session=target.take_control(character,controlled->first))){rollback();return false;}
    }catch(const std::exception&){rollback();return false;}
    if(!domain_->transfer_residence(character,*previous,destination)){rollback();return false;}
    if(!source.unmount_character(character)){
        domain_->transfer_residence(character,destination,*previous);rollback();return false;
    }
    // 提交阶段不重新创建资产，不依赖两个场景具有同一种几何/物理类型。
    if(player_control){
        auto& binding=controlled->second;binding.address=destination;binding.session=session;
        if(local_&&local_->player_id==binding.player_id){
            local_=binding;target.bind_local(session);
        }
    }
    sleep_if_idle(previous->scene_id);return true;
}
std::optional<GameHost::Binding> GameHost::visit_planet(uint64_t player,uint64_t universe,uint64_t planet){
    const auto scene=directory_.landing_scene(universe,planet);
    return scene?move_player(player,{universe,scene}):std::nullopt;
}
bool GameHost::step_host(){
    update(20);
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
