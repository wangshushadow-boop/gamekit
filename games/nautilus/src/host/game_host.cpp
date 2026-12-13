#include "nautilus/game_host.hpp"
#include "gamekit/actor/controller.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <unordered_set>

namespace nautilus {
GameHost::GameHost(const std::filesystem::path& root,uint64_t next_item_id,EntityId next_entity_id)
    :root_(root),rules_(load_universe_config(root/"templates/universe.yaml")),entities_(std::make_shared<EntityRegistry>(next_entity_id)),detached_(root,load_config(root/"world.yaml"),item_ids_){
    if(!item_ids_->initialize(next_item_id))throw std::invalid_argument("无效的物品编号水位");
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
    ensure(host->attach_player(player_id,player_id,{universe,host->directory_.spawn(universe)}).has_value());
    ensure(host->select_local_view(player_id));
    return host;
}
bool GameHost::select_local_view(uint64_t player){
    const auto it=online_.find(player);
    if(it==online_.end())return false;
    auto& selected=runtime(it->second.address.instance_id);
    if(selected.kind()!=SceneKind::surface)return false; // 当前本地客户端只实现地表表现
    if(local_&&local_->player_id!=player)runtime(local_->address.instance_id).bind_local(0);
    selected.bind_local(it->second.session);local_=it->second;return true;
}
bool GameHost::grant_starter_items(uint64_t id){
    const auto at=residence(id);
    return at?runtime(at->instance_id).grant_starter_items(id):detached_.grant_starter_items(id);
}
bool GameHost::create_universe(uint64_t id,uint64_t seed){return directory_.add(UniverseRecord{id,seed});}
bool GameHost::create_planet(PlanetRecord v){return directory_.add(v);}
bool GameHost::create_instance(uint64_t instance,uint64_t scene_id,const std::optional<SurfaceInstanceData>& initial){
    auto it=directory_.definitions().find(scene_id);
    if(it==directory_.definitions().end()||(initial&&it->second.kind!=SceneKind::surface))return false;
    InstanceRecord v{instance,scene_id,{}};
    if(it->second.kind==SceneKind::surface)v.data=initial.value_or(SurfaceInstanceData{});
    const auto* surface=std::get_if<SurfaceInstanceData>(&v.data);
    if(surface&&surface->progress){
        std::unordered_set<uint64_t> imported;
        for(const auto& facility:surface->progress->facilities)for(const auto& row:facility.items){
            const auto id=row.item_id;
            if(!id||id>=item_ids_->next()||!imported.insert(id).second||
               detached_.contains_item(id)||scenes_.contains_item(id))return false;
        }
    }
    if(directory_.instances().contains(instance))return false;
    try{
        if(surface&&surface->progress&&!entities_->restore_surface(instance,*surface->progress)){
            entities_->destroy_instance(instance);return false;
        }
        if(directory_.add(std::move(v)))return true;
    }catch(...){entities_->destroy_instance(instance);throw;}
    entities_->destroy_instance(instance);return false;
}
bool GameHost::valid_drop(uint64_t instance,const Drop& data)const{
    if(!directory_.instances().contains(instance)||!data.quantity||!detached_.valid_item(data.definition))return false;
    if(directory_.kind(instance)==SceneKind::surface){
        const auto* pose=std::get_if<SurfacePose>(&data.placement);
        return pose&&valid_surface_placement(*pose);
    }
    const auto* pose=std::get_if<CartesianPose>(&data.placement);
    return pose&&pose->valid();
}
EntityId GameHost::spawn_drop(InstanceAddress owner,Drop data){
    if(!directory_.valid_address(owner)||instance_busy(owner.instance_id)||!valid_drop(owner.instance_id,data))return 0;
    const auto id=entities_->create(EntityKind::drop,owner.instance_id);
    try{
        auto it=drops_.emplace(id,std::move(data)).first;
        if(scenes_.active(owner.instance_id))
            runtime(owner.instance_id).cells_.put(id,spatial_position(it->second.placement),Layer::drop);
    }catch(...){drops_.erase(id);entities_->retire(id,{EntityKind::drop,owner.instance_id});throw;}
    return id;
}
const GameHost::Drop* GameHost::drop(EntityId id)const{
    const auto it=drops_.find(id);
    return it==drops_.end()?nullptr:&it->second;
}
bool GameHost::move_drop(EntityId id,InstanceAddress source,InstanceAddress target,ScenePlacement placement){
    auto it=drops_.find(id);
    if(it==drops_.end()||!directory_.valid_address(source)||!directory_.valid_address(target)||
       instance_busy(source.instance_id)||instance_busy(target.instance_id))return false;
    auto& data=it->second;
    if(source==target||entity(id)!=EntityRecord{EntityKind::drop,source.instance_id}||
       !valid_drop(target.instance_id,{data.definition,data.quantity,placement}))return false;
    auto* destination=scenes_.active(target.instance_id)?&runtime(target.instance_id).cells_:nullptr;
    if(destination)destination->put(id,spatial_position(placement),Layer::drop);
    if(!entities_->transfer(id,{EntityKind::drop,source.instance_id},target.instance_id)){
        if(destination)destination->erase(id);
        return false;
    }
    if(scenes_.active(source.instance_id))runtime(source.instance_id).cells_.erase(id);
    data.placement=placement;
    return true;
}
bool GameHost::destroy_drop(EntityId id,InstanceAddress owner){
    if(!directory_.valid_address(owner)||instance_busy(owner.instance_id)||
       !entities_->retire(id,{EntityKind::drop,owner.instance_id}))return false;
    if(scenes_.active(owner.instance_id))runtime(owner.instance_id).cells_.erase(id);
    drops_.erase(id);return true;
}
bool GameHost::create_player(uint64_t id,std::string key){
    return (key.empty()||valid_character_key(key))&&directory_.add(PlayerRecord{id,std::move(key)});
}
bool GameHost::create_character(uint64_t id,const CharacterData* saved,bool starter){
    // 单独导入角色也必须检查其他活动域和休眠仓库。完整恢复使用统一去重表。
    if(saved){
        for(const auto& item:saved->equipped)if(scenes_.contains_item(item.item_id))return false;
        for(const auto& item:saved->stacks)if(scenes_.contains_item(item.item_id))return false;
    }
    return add_character(id,saved,starter);
}
bool GameHost::add_character(uint64_t id,const CharacterData* saved,bool starter,EntityId restored){
    if(!id||directory_.characters().contains(id))return false;
    // 导入模板创建新实体。只有完整读档能恢复原编号。
    if(restored&&!entities_->restore(restored,EntityKind::character,0))return false;
    const auto entity=restored?restored:entities_->create(EntityKind::character,0);
    auto rollback=[&]{directory_.remove_character(id);entities_->retire(entity,{EntityKind::character,0});};
    try{
        if(directory_.add(CharacterRecord{id,entity})&&detached_.create(id,entity,saved,starter))return true;
    }catch(...){rollback();throw;}
    rollback();return false;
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
bool GameHost::mount_instance(uint64_t scene,InstanceMount mount){
    if(!directory_.mount(scene,mount))return false;
    try{
        const auto& record=directory_.instances().at(scene);
        const InstanceAddress address{mount.universe_id,scene};
        if(!scenes_.valid_mount(address)){
            directory_.unmount(scene);return false;
        }
        if(record.activity==InstanceActivity::always&&!activate_instance(address)){
            directory_.unmount(scene);return false;
        }
    }catch(...){directory_.unmount(scene);throw;}
    return true;
}
bool GameHost::unmount_instance(uint64_t id){
    if(!directory_.mounts().contains(id))return false;
    if(scenes_.active(id)&&!deactivate_instance(id))return false;
    for(const auto& [u,s]:directory_.spawns())if(s==id){directory_.clear_spawn(u);break;}
    std::erase_if(locations_,[&](const auto& row){return row.second.address.instance_id==id;});
    return directory_.unmount(id);
}
bool GameHost::destroy_instance(uint64_t id){
    if(directory_.mounts().contains(id)||scenes_.active(id))return false;
    // 资产回执按实例寻址，禁止销毁后重用仍被引用的编号。
    for(const auto& [tx,row]:asset_transactions_)if(row.address.instance_id==id)return false;
    if(!directory_.remove_instance(id))return false;
    std::erase_if(drops_,[&](const auto& row){return entity(row.first)->instance_id==id;});
    entities_->destroy_instance(id);return true;
}
nautilus_error GameHost::organization_action(uint64_t player,uint32_t op,uint64_t target,uint32_t rights){
    if(!online_.contains(player))return NAUTILUS_DENIED;
    using gamekit::organization::Error;
    auto candidate=std::make_shared<OrganizationManager>(*organizations_);
    Error result=Error::invalid_argument;
    switch(op){
        // 当前游戏不开放解散和移交，沿用创始人的编号作为组织编号。
        case 1:result=candidate->create(player,player);break;
        case 2:
            if(!directory_.players().contains(target))return NAUTILUS_INVALID_ARGUMENT;
            result=candidate->invite(player,target);break;
        case 3:result=candidate->accept(player,target);break;
        case 4:result=candidate->leave(player);break;
        case 5:
            if(rights&~NAUTILUS_ASSET_ALL)return NAUTILUS_DENIED;
            result=rights?candidate->set_role(player,target,rights):candidate->remove_member(player,target);
            break;
        default:return NAUTILUS_INVALID_ARGUMENT;
    }
    if(result!=Error::none)return NAUTILUS_DENIED;
    scenes_.publish_organizations(candidate);
    organizations_=std::move(candidate);
    return NAUTILUS_OK;
}
const GameHost::AssetTransaction* GameHost::asset_receipt(uint64_t player,uint64_t serial)const noexcept{
    const auto it=asset_receipt_index_.find(player);
    if(it==asset_receipt_index_.end()||it->second.empty())return nullptr;
    if(!serial)return &asset_transactions_.at(it->second.rbegin()->second);
    const auto row=it->second.find(serial);return row==it->second.end()?nullptr:&asset_transactions_.at(row->second);
}
bool GameHost::current(const Binding& binding)const noexcept{
    const auto it=online_.find(binding.player_id);
    return it!=online_.end()&&it->second==binding&&residence(binding.character_id)==binding.address;
}
bool GameHost::post_motion(const Binding& binding,uint64_t sequence,input::Command command){
    return current(binding)&&!instance_busy(binding.address.instance_id)&&runtime(binding.address.instance_id).post({binding,sequence,std::move(command)});
}
int32_t GameHost::dispatch_input(const Binding& binding,uint64_t sequence,input::Command command){
    simulation_transactions_.clear();
    if(!current(binding)||instance_busy(binding.address.instance_id))return NAUTILUS_DENIED;
    auto& scene=runtime(binding.address.instance_id);
    int32_t result=NAUTILUS_DENIED;
    auto changes=scene.observe([&]{result=scene.dispatch({binding,sequence,std::move(command)});});
    record_changes(binding.address,std::move(changes));
    return result;
}
int32_t GameHost::replay_asset(uint64_t player,uint64_t serial,InstanceAddress address,std::string_view request)const{
    const auto* receipt=serial?asset_receipt(player,serial):nullptr;
    return receipt&&receipt->address==address&&receipt->request==request?receipt->result:NAUTILUS_STALE_REVISION;
}
int32_t GameHost::transact_asset(const Binding& binding,uint64_t sequence,uint64_t serial,std::string request,
    const asset::Request& command,bool& committed){
    committed=false;
    if(!current(binding)||instance_busy(binding.address.instance_id))return NAUTILUS_DENIED;
    const auto player=binding.player_id;
    const auto address=binding.address;
    if(!serial||serial>9007199254740991ULL||request.empty()||request.size()>200)return NAUTILUS_INVALID_ARGUMENT;
    const auto* previous=asset_receipt(player);
    const auto high=previous?previous->serial:0;
    if(serial<=high)return replay_asset(player,serial,address,request);
    if(serial!=high+1)return NAUTILUS_STALE_REVISION;
    // 提前分配日志与索引节点；异常终止宿主，不发布半提交状态。
    const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
    if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
    auto& index=asset_receipt_index_[player];
    auto [it,inserted]=asset_transactions_.emplace(id,AssetTransaction{id,player,binding.character_id,serial,tick_,address,std::move(request),0});
    if(!inserted)throw std::logic_error("资产事务编号冲突");
    try{
        if(!index.emplace(serial,id).second)throw std::logic_error("资产序号冲突");
        if(const auto* org=std::get_if<asset::Organization>(&command))
            it->second.result=organization_action(player,org->operation,org->target,org->rights);
        else{
            const auto& scene_command=std::get<asset::Command>(command);
            const auto* grant=std::get_if<asset::Grant>(&scene_command);
            if(grant&&!directory_.players().contains(grant->member))it->second.result=NAUTILUS_INVALID_ARGUMENT;
            else it->second.result=runtime(address.instance_id).dispatch({binding,sequence,scene_command});
        }
    }
    catch(...){index.erase(serial);asset_transactions_.erase(it);throw;}
    committed=true;return it->second.result;
}
bool GameHost::destroy_player(uint64_t id){
    if(online_.contains(id)||organizations().references(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.player==id)return false;
    // 持久资产关系仍引用该玩家时禁止删除身份。
    for(const auto& [instance_id,scene]:directory_.instances()){
        const auto data=scenes_.capture(instance_id);
        const auto* surface=std::get_if<SurfaceInstanceData>(&data);
        if(!surface||!surface->progress)continue;
        for(const auto& row:surface->progress->building_access)
            if(row.access.owner==id||row.access.grants.contains(id))return false;
        for(const auto& row:surface->progress->facilities)
            for(const auto& job:row.jobs)if(job.task.initiator==id)return false;
        for(const auto& job:surface->progress->production_history)if(job.task.initiator==id||job.recipient==id)return false;
    }
    if(!directory_.remove_player(id))return false;
    asset_receipt_index_.erase(id);return true;
}
bool GameHost::destroy_character(uint64_t id){
    if(!directory_.characters().contains(id)||residence(id)||directory_.character_owner(id))return false;
    for(const auto& [tx,row]:asset_transactions_)if(row.character==id)return false;
    if(!detached_.destroy(id))return false;
    if(!entities_->retire(character_entity(id),{EntityKind::character,0}))throw std::logic_error("角色归属错误");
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
    const auto scene=next_id(directory_.instances());
    const auto definition=next_id(directory_.definitions());
    ensure(define_scene({definition}));ensure(create_instance(scene,definition));ensure(mount_instance(scene,{universe,planet_id}));ensure(set_spawn(universe,scene));
    rules_.populate(directory_,universe);
}
void GameHost::apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    scenes_.require_idle();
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
        // 先验证存档和所有运行域，再向未驻留角色域和活动场景发布模板。
        auto persisted=save();
        try{GameHost::restore(root,persisted,false);}
        catch(const std::exception&){throw std::runtime_error("此修改与现有角色或世界资产不相容");}
        detached_.apply_rules(root,path,true);
        scenes_.apply_asset_rules(root,path,true);
        if(!validate_only){
            detached_.apply_rules(root,path,false);
            scenes_.apply_asset_rules(root,path,false);
            root_=root;
        }
        return;
    }
    if(path=="templates/performance.yaml"){
        const auto config=load_performance_config(root/path);
        if(validate_only)return;
        // 在帧间一次性发布新网格，保留全部图层和在途实体。
        std::vector<std::pair<SceneRuntime*,SceneIndex>> prepared;
        scenes_.for_each_active([&](uint64_t id){
            auto& scene=runtime(id);
            auto& cells=prepared.emplace_back(&scene,scene.cells_).second;
            cells.configure(config.cell_m,config.spatial_index);
        });
        for(auto& [scene,cells]:prepared){
            scene->cells_=std::move(cells);
            scene->scheduler_=SystemScheduler(config);
        }
    }else scenes_.apply_rules(root,path,validate_only);
    if(!validate_only){
        if(path=="world.yaml")detached_.set_creation_profile(load_config(root/path));
        root_=root;
    }
}
std::vector<PlanetEntry> GameHost::planets(uint64_t universe)const{
    if(!universe)universe=universe_id();
    std::vector<PlanetEntry> rows;
    for(const auto& [id,at]:directory_.placements())if(at.universe_id==universe){
        const auto& p=directory_.planets().at(id);const auto owner=directory_.owner(id);
        const auto status=p.public_access?NAUTILUS_PUBLIC:owner?NAUTILUS_PRIVATE:p.abandoned?NAUTILUS_ABANDONED:NAUTILUS_UNCLAIMED;
        rows.push_back({{id,owner,at.x,at.y,at.z,p.style,p.seed,static_cast<uint32_t>(status),0},directory_.has_surface(universe,id)});
    }
    return rows;
}
nautilus_universe_state GameHost::state()const{
    return {local_?local_->player_id:0,local_?directory_.home(local_->player_id):0,
        local_?directory_.mounts().at(local_->address.instance_id).planet_id:0,tick_,static_cast<uint32_t>(planets().size()),0};
}
bool GameHost::get_weather(uint64_t id,nautilus_weather_state& out)const noexcept{
    const auto it=directory_.planets().find(id);if(it==directory_.planets().end())return false;
    out=scenes_.weather(it->second);return true;
}
nautilus_error GameHost::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return local_?local_surface().submit_input(walk,steer,flags,action,locked_id):NAUTILUS_DENIED;
}
uint32_t GameHost::update(double elapsed_ms){
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    const auto steps=clock_.advance(elapsed_ms).steps;
    simulation_transactions_.clear();
    for(auto& batch:scenes_.advance_local(elapsed_ms))record_changes(batch.address,std::move(batch.entries));
    tick_+=steps;return steps;
}
void GameHost::record_changes(InstanceAddress address,std::vector<AssetChange> entries){
    for(auto& [character,request]:entries){
        if(residence(character)!=address)throw std::logic_error("非驻留场景提交角色资产");
        const auto id=asset_transactions_.empty()?1:asset_transactions_.rbegin()->first+1;
        if(id>9007199254740991ULL)throw std::overflow_error("资产事务编号耗尽");
        asset_transactions_.emplace(id,AssetTransaction{id,directory_.character_owner(character),character,0,tick_,address,std::move(request),NAUTILUS_OK});
        simulation_transactions_.push_back(id);
    }
}
void GameHost::pause_local(){
    if(!local_)return;
    auto& surface=local_surface();
    surface.pause();
    if(!surface.multiplayer()){
        runtime(local_->address.instance_id).reset_clock();
        if(scenes_.size()==1)clock_.reset();
    }
}
void GameHost::start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user,unsigned workers){
    if(local_)throw std::logic_error("本地视图不能作为权威宿主");
    root_=root;
    scenes_.start(sampler,user,workers);
}
std::optional<InstanceAddress> GameHost::residence(uint64_t id)const noexcept{
    const auto it=directory_.characters().find(id);
    if(it==directory_.characters().end())return {};
    const auto record=entity(it->second.entity_id);
    if(!record||!record->instance_id)return {};
    return InstanceAddress{directory_.mounts().at(record->instance_id).universe_id,record->instance_id};
}
CharacterData GameHost::capture_character(uint64_t id)const{
    const auto at=residence(id);
    return at?runtime(at->instance_id).capture_character(id):detached_.capture(id);
}
std::optional<CharacterLocation> GameHost::character_location(uint64_t id)const{
    if(const auto at=residence(id))return CharacterLocation{*at,runtime(at->instance_id).character_placement(id)};
    const auto it=locations_.find(id);return it==locations_.end()?std::nullopt:std::optional<CharacterLocation>{it->second};
}
bool GameHost::place_character(uint64_t character,InstanceAddress address,const std::optional<ScenePlacement>& pose,ControllerKind kind){
    if(!directory_.characters().contains(character)||residence(character)||
       !gamekit::actor::ControllerBinding{kind}.valid()||!directory_.valid_address(address))return false;
    if(instance_busy(address.instance_id)||!activate_instance(address))return false;
    auto& target=runtime(address.instance_id);
    bool staged=false;
    try{
        staged=target.stage(character,detached_.capture(character),pose,kind);
        if(!staged){scenes_.sleep_if_idle(address.instance_id);return false;}
        if(!entities_->transfer(character_entity(character),{EntityKind::character,0},address.instance_id))
            throw std::logic_error("角色入场归属错误");
    }catch(...){
        if(staged)target.retire(character);
        scenes_.sleep_if_idle(address.instance_id);
        throw;
    }
    if(!detached_.destroy(character))throw std::logic_error("未驻留角色缺失");
    locations_.erase(character);
    return true;
}
bool GameHost::remove_character_from_scene(uint64_t character){
    const auto at=residence(character);if(!at||instance_busy(at->instance_id))return false;
    auto& active=runtime(at->instance_id);
    if(active.character_controller(character)==ControllerKind::player)return false;
    const auto data=active.capture_character(character);
    if(!detached_.create(character,data.entity_id,&data))return false;
    try{locations_.insert_or_assign(character,CharacterLocation{*at,active.character_placement(character)});}
    catch(...){detached_.destroy(character);throw;}
    if(!entities_->transfer(data.entity_id,{EntityKind::character,at->instance_id},0)){
        locations_.erase(character);detached_.destroy(character);return false;
    }
    active.retire(character);
    scenes_.sleep_if_idle(at->instance_id);
    return true;
}
bool GameHost::set_character_controller(uint64_t character,ControllerKind kind){
    const auto at=residence(character);
    return at&&runtime(at->instance_id).set_controller(character,kind);
}
std::optional<GameHost::Binding> GameHost::control_character(uint64_t player,uint64_t character){
    const auto at=residence(character);
    if(!rules_.can_control(directory_,player,character)||!at||online_.contains(player)||generation_==UINT64_MAX)return {};
    auto [entry,inserted]=online_.emplace(player,Binding{*at,0,player,character});
    if(!inserted)return {};
    uint64_t session=0;
    try{session=runtime(at->instance_id).take_control(character,player);}
    catch(...){online_.erase(entry);throw;}
    if(!session){online_.erase(entry);return {};}
    entry->second.session=session;entry->second.generation=++generation_;return entry->second;
}
bool GameHost::release_player_control(uint64_t player,ControllerKind next){
    const auto it=online_.find(player);if(it==online_.end())return false;
    const auto binding=it->second;
    if(!runtime(binding.address.instance_id).release_control(binding.session,next))return false;
    runtime(binding.address.instance_id).discard(binding.session);
    online_.erase(it);
    if(local_&&local_->player_id==player)local_.reset();
    return true;
}
std::optional<GameHost::Binding> GameHost::attach_player(uint64_t player,uint64_t character,InstanceAddress address){
    if(!rules_.can_control(directory_,player,character)||online_.contains(player)||!directory_.valid_address(address))return {};
    if(const auto at=residence(character))return *at==address?control_character(player,character):std::nullopt;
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
    if(auto at=residence(character);at&&instance_busy(at->instance_id))return {};
    const auto last=character_location(character);
    const auto address=login_address(key);
    if(!address||instance_busy(address->instance_id))return {};
    std::optional<Binding> binding;
    try{binding=attach_player(player,character,*address);}catch(const std::runtime_error&){return {};}
    // 出生时自动认领是可选规则，失败不撤销已提交的角色绑定。
    if(binding&&rules_.config().auto_claim_spawn&&!last&&!directory_.home(player)){
        const auto planet=directory_.mounts().at(address->instance_id).planet_id;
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
std::optional<GameHost::Binding> GameHost::move_player(uint64_t player,InstanceAddress destination){
    const auto it=online_.find(player);
    if(it==online_.end()||!move_character(it->second.character_id,destination))return {};
    return it->second;
}
bool GameHost::move_character(uint64_t character,InstanceAddress destination){
    const auto previous=residence(character);
    if(!previous||instance_busy(previous->instance_id)||instance_busy(destination.instance_id)||!rules_.can_travel(directory_,*previous,destination))return false;
    if(*previous==destination)return true;
    const auto controlled=std::find_if(online_.begin(),online_.end(),[&](const auto& row){return row.second.character_id==character;});
    auto* binding=controlled==online_.end()?nullptr:&controlled->second;
    if(binding&&generation_==UINT64_MAX)return false;
    if(binding&&binding->address!=*previous)throw std::logic_error("控制关系不一致");
    const bool local=binding&&local_&&local_->player_id==binding->player_id;
    if(local&&directory_.kind(destination.instance_id)!=SceneKind::surface)return false;
    auto session=scenes_.transfer({*previous,destination,character,binding?binding->player_id:0,binding?binding->session:0,local});
    if(!session)return false;
    if(binding){
        binding->address=destination;binding->session=*session;binding->generation=++generation_;
        if(local)local_=*binding;
    }
    scenes_.sleep_if_idle(previous->instance_id);return true;
}
std::optional<InstanceAddress> GameHost::destination(uint64_t universe,uint64_t planet,uint64_t instance,uint64_t player)const{
    if(!universe||bool(planet)==bool(instance))return {};
    if(instance){
        InstanceAddress target{universe,instance};
        if(!directory_.selectable(target))return {};
        return target;
    }
    // 只读宿主路由表，不访问工作线程持有的运行时。人数相同按实例编号稳定选择。
    std::optional<InstanceAddress> best;
    size_t minimum=online_.size()+1;
    for(const auto& [id,m]:directory_.mounts()){
        if(m.universe_id!=universe||m.planet_id!=planet||directory_.kind(id)!=SceneKind::surface)continue;
        InstanceAddress candidate{universe,id};
        size_t users=0;
        for(const auto& [who,b]:online_)if(b.address==candidate){
            if(who==player)return candidate;
            ++users;
        }
        if(users<minimum){minimum=users;best=candidate;}
    }
    return best;
}
std::optional<GameHost::Binding> GameHost::visit_planet(uint64_t player,uint64_t universe,uint64_t planet){
    const auto target=destination(universe,planet,0,player);
    return target?move_player(player,*target):std::nullopt;
}
std::optional<InstanceAddress> GameHost::login_address(const std::string& key)const{
    const auto player=directory_.player_for(key);
    const auto character=player?rules_.choose_character(directory_,player):0;
    // 仅查询目录，避免登录排队时读取工作线程持有的角色位姿。
    if(auto at=residence(character))return at;
    const auto last=character_location(character);
    const auto spawn=rules_.choose_spawn(directory_,last);
    if(!spawn||last||directory_.kind(spawn->instance_id)!=SceneKind::surface)return spawn;
    return destination(spawn->universe_id,directory_.mounts().at(spawn->instance_id).planet_id,0,player);
}
size_t GameHost::schedule_host(){
    const auto count=scenes_.schedule();
    ++tick_;
    return count;
}
std::vector<uint64_t> GameHost::collect_host(bool wait){
    auto batches=scenes_.collect(wait);
    simulation_transactions_.clear();
    std::vector<uint64_t> ids;
    ids.reserve(batches.size());
    for(auto& batch:batches){
        ids.push_back(batch.address.instance_id);
        record_changes(batch.address,std::move(batch.entries));
    }
    return ids;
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
