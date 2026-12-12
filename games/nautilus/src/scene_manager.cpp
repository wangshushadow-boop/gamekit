#include "nautilus/scene_manager.hpp"
#include <algorithm>

namespace nautilus {
std::unique_ptr<SceneRuntime> SceneManager::build_scene(SceneAddress address,bool validate_only)const{
    if(!directory_.valid_address(address))return {};
    const auto& record=directory_.scenes().at(address.scene_id);
    const auto& mount=directory_.mounts().at(address.scene_id);
    const auto planet=directory_.planets().find(mount.planet_id);
    return composer_.compose(root_,record,planet==directory_.planets().end()?nullptr:&planet->second,
        ids_,tick_,validate_only);
}
bool SceneManager::activate(SceneAddress address){
    if(!directory_.valid_address(address))return false;
    if(scenes_.contains(address.scene_id))return true;
    auto next=build_scene(address);
    if(!next)return false;
    next->set_organizations(organizations_);
    auto definition=next->definition();
    auto [it,inserted]=scenes_.emplace(address.scene_id,std::move(next));
    if(!inserted)return false;
    try{directory_.set_scene_data(address.scene_id,std::move(definition));}
    catch(...){scenes_.erase(it);throw;}
    return true;
}
std::optional<uint64_t> SceneManager::transfer(const Transfer& request){
    const auto [from,to,id,player,old_session,local]=request;
    if(from==to||!directory_.valid_address(from)||!active(from.scene_id))return {};
    auto& source=at(from.scene_id);
    const auto kind=source.character_controller(id);
    if(bool(player)!=(kind==ControllerKind::player))throw std::logic_error("场景控制关系不一致");
    try{if(!activate(to))return {};}catch(const std::runtime_error&){return {};}
    auto& target=at(to.scene_id);
    bool prepared=false;
    uint64_t session=0;
    auto rollback=[&]{if(prepared)target.retire(id);sleep_if_idle(to.scene_id);};
    // 帧间交接只传递值快照。目标就绪前保留源会话及收件箱，失败可继续运行。
    try{
        const auto data=source.capture_character(id);
        prepared=target.stage(id,data,{},player?ControllerKind::none:kind);
        if(!prepared){rollback();return {};}
        if(player&&!(session=target.take_control(id,player))){rollback();return {};}
        if(local)target.bind_local(session);
    }catch(const std::exception&){rollback();return {};}
    source.retire(id);
    if(old_session)source.discard(old_session);
    return session;
}
bool SceneManager::deactivate(uint64_t id){
    const auto it=scenes_.find(id);if(it==scenes_.end()||it->second->has_residents())return false;
    directory_.set_scene_data(id,it->second->capture_data(tick_));
    if(directory_.scenes().at(id).activity==SceneActivity::always)check_permanent_=true;
    scenes_.erase(it);return true;
}
void SceneManager::sleep_if_idle(uint64_t id){
    if(scenes_.contains(id)&&rules_.should_sleep(directory_.scenes().at(id).activity,scenes_.at(id)->has_residents())){
        // 休眠是优化；快照分配失败时保留活动实例及权威数据。
        try{deactivate(id);}catch(...){}
    }
}
bool SceneManager::set_activity(uint64_t id,SceneActivity activity){
    if(!directory_.scenes().contains(id)||activity>SceneActivity::always)return false;
    if(activity==SceneActivity::always){
        const auto it=directory_.mounts().find(id);
        if(it!=directory_.mounts().end()&&!activate({it->second.universe_id,id}))return false;
    }
    directory_.set_activity(id,activity);
    if(activity==SceneActivity::on_demand)sleep_if_idle(id);
    return true;
}
bool SceneManager::contains_item(uint64_t item)const noexcept{
    for(const auto& [id,scene]:scenes_)if(scene->domain_.contains_item(item))return true;
    // 激活时进度已从目录取走，目录中只剩休眠场景的仓库。
    for(const auto& [id,record]:directory_.scenes()){
        const auto* data=std::get_if<SurfaceSceneData>(&record.data);
        if(data&&data->progress)for(const auto& facility:data->progress->facilities)
            for(const auto& row:facility.items)if(row.item_id==item)return true;
    }
    return false;
}
bool SceneManager::valid_mount(SceneAddress address)const{
    const auto& record=directory_.scenes().at(address.scene_id);
    const auto* data=std::get_if<SurfaceSceneData>(&record.data);
    return !data||!data->progress||build_scene(address,true)!=nullptr;
}
SceneData SceneManager::capture(uint64_t id)const{
    const auto it=scenes_.find(id);
    return it==scenes_.end()?directory_.scenes().at(id).data:it->second->capture_data(tick_);
}
void SceneManager::start(nautilus_pose_sampler sampler,void* user,unsigned workers){
    if(workers>64)throw std::invalid_argument("场景线程数超过上限");
    composer_.set_sampler(sampler,user);
    if(sampler)if(const auto address=rules_.choose_spawn(directory_)){
        if(!build_scene(*address,true))throw std::runtime_error("出生场景无法装配");
    }
    for(auto& [id,live]:scenes_)composer_.bind_sampler(*live);
    activate_permanent();
    executor_.reset();
    const auto cores=std::thread::hardware_concurrency();
    workers_=workers?workers:std::min(8u,cores>2?cores-1:std::max(1u,cores));
}
void SceneManager::activate_permanent(){
    for(const auto& [id,mount]:directory_.mounts()){
        if(directory_.scenes().at(id).activity==SceneActivity::always&&!activate({mount.universe_id,id}))
            throw std::runtime_error("常驻场景无法装配");
    }
    check_permanent_=false;
}
void SceneManager::publish_organizations(const OrganizationDirectory& organizations){
    // 权限更新只发布不可变快照，不向场景传递世界目录的引用。
    organizations_=std::make_shared<const OrganizationDirectory>(organizations);
    for(auto& [id,instance]:scenes_)instance->set_organizations(organizations_);
}
void SceneManager::apply_asset_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
    for(auto& [id,instance]:scenes_)instance->apply_asset_rules(root,path,validate_only);
}
std::vector<SceneManager::Changes> SceneManager::advance(double elapsed_ms){
    if(check_permanent_)activate_permanent();
    // 先冻结场景地址和任务顺序。并行阶段不访问世界目录、在线路由或网络连接。
    std::vector<SceneRuntime*> jobs;
    std::vector<Changes> batches;
    jobs.reserve(scenes_.size());batches.reserve(scenes_.size());
    for(auto& [id,instance]:scenes_){
        jobs.push_back(instance.get());
        batches.push_back({{directory_.mounts().at(id).universe_id,id},{}});
    }
    auto step=[&](size_t i){batches[i].entries=jobs[i]->run_frame(elapsed_ms);};
    if(workers_>1&&jobs.size()>1){
        if(!executor_)executor_=std::make_unique<SceneExecutor>(workers_);
        executor_->run(jobs.size(),step);
    }else for(size_t i=0;i<jobs.size();++i)step(i);
    // 汇合后按场景编号提交日志，工作线程完成顺序不会改变世界事务顺序。
    std::erase_if(batches,[](const auto& batch){return batch.entries.empty();});
    return batches;
}
}
