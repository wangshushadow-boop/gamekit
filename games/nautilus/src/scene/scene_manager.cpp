#include "nautilus/core/timing.hpp"
#include "nautilus/scene_manager.hpp"
#include <algorithm>
#include <chrono>
#include <thread>
#include <type_traits>

namespace nautilus {
struct ConfigChange;
std::unique_ptr<SceneRuntime> SceneManager::build_scene(uint64_t instance,bool validate_only)const{
    ConfigScope scope(root_,documents_);
    const auto& record=directory_.instances().at(instance);
    const auto& mount=directory_.mounts().at(instance);
    const auto planet=directory_.planets().find(mount.planet_id);
    return composer_.compose(root_,directory_.kind(record.id),record,planet==directory_.planets().end()?nullptr:&planet->second,
        ids_,tick_,validate_only,entities_);
}
bool SceneManager::activate(InstanceAddress address){
    if(!directory_.valid_address(address))return false;
    if(scenes_.contains(address.instance_id))return true;
    auto next=build_scene(address.instance_id);
    if(!next)return false;
    // 休眠只保留权威状态，激活前按唯一归属重建掉落物的空间条目。
    for(const auto& [id,data]:drops_)if(entities_->lookup(id)->instance_id==address.instance_id)
        next->cells_.put(id,spatial_position(data.placement),Layer::drop);
    next->set_organizations(organizations_);
    auto active=next->active_data();
    auto [it,inserted]=scenes_.emplace(address.instance_id,std::move(next));
    if(!inserted)return false;
    try{
        // 先复核候选数据和实体归属，发布失败时目录仍持有原休眠快照。
        static_assert(std::is_nothrow_move_assignable_v<InstanceData>);
        if(!valid_instance_data(directory_.kind(address.instance_id),active))
            throw std::logic_error("场景激活数据与类型不一致");
        if(auto* surface=dynamic_cast<SurfaceScene*>(it->second.get()))surface->publish_entities();
        directory_.set_instance_data(address.instance_id,std::move(active));
    }
    catch(...){scenes_.erase(it);throw;}
    return true;
}
std::optional<uint64_t> SceneManager::transfer(const InstanceBinding& binding,InstanceAddress to,bool local){
    const auto from=binding.address;
    const auto id=binding.character_id;
    // 两端写权限均已交回宿主，才可读取源角色、装配目标。
    if(busy(from.instance_id)||busy(to.instance_id)||from==to)return {};
    if(!directory_.valid_address(from)||!active(from.instance_id))return {};
    auto& source=at(from.instance_id);
    if(source.character_controller(id)!=ControllerKind::player)return {};
    try{
        if(!activate(to))return {};
    }catch(const std::runtime_error&){return {};}

    auto& target=at(to.instance_id);
    bool staged=false;
    auto commit=[&]()->std::optional<uint64_t>{
        const auto data=source.capture_character(id);
        staged=target.stage(id,data,{},ControllerKind::none);
        if(!staged)return {};
        const auto session=target.take_control(id,binding.player_id);
        if(!session)return {};
        if(local)target.bind_local(session);
        if(!entities_->transfer(data.entity_id,{EntityKind::character,from.instance_id},to.instance_id))return {};
        return session;
    };
    // 实体归属是提交点。此前的失败只撤销目标副本，源会话及收件箱保持原样。
    std::optional<uint64_t> session;
    try{session=commit();}
    catch(const std::exception&){session.reset();}
    if(!session){
        if(staged)target.retire(id);
        sleep_if_idle(to.instance_id);
        return {};
    }
    source.retire(id);
    source.discard(binding.session);
    return session;
}
bool SceneManager::deactivate(uint64_t id){
    const auto it=scenes_.find(id);if(it==scenes_.end()||busy(id)||it->second->has_residents())return false;
    directory_.set_instance_data(id,it->second->capture_data(tick_));
    if(directory_.instances().at(id).activity==InstanceActivity::always)check_permanent_=true;
    scenes_.erase(it);return true;
}
void SceneManager::sleep_if_idle(uint64_t id){
    if(!busy(id)&&scenes_.contains(id)&&rules_.should_sleep(directory_.instances().at(id).activity,scenes_.at(id)->has_residents())){
        // 休眠是优化；快照分配失败时保留活动实例及权威数据。
        try{deactivate(id);}catch(...){}
    }
}
bool SceneManager::set_activity(uint64_t id,InstanceActivity activity){
    if(busy(id)||!directory_.instances().contains(id)||activity>InstanceActivity::always)return false;
    if(activity==InstanceActivity::always){
        const auto it=directory_.mounts().find(id);
        if(it!=directory_.mounts().end()&&!activate({it->second.universe_id,id}))return false;
    }
    directory_.set_activity(id,activity);
    if(activity==InstanceActivity::on_demand)sleep_if_idle(id);
    return true;
}
void SceneManager::require_idle()const{
    if(!idle())throw std::logic_error("操作需要全部场景交还写权限");
}
bool SceneManager::contains_item(uint64_t item)const{
    require_idle();
    for(const auto& [id,scene]:scenes_)if(scene->domain_.contains_item(item))return true;
    // 激活时进度已从目录取走，目录中只剩休眠场景的仓库。
    for(const auto& [id,record]:directory_.instances()){
        const auto* data=std::get_if<SurfaceInstanceData>(&record.data);
        if(data&&data->progress)for(const auto& facility:data->progress->facilities)
            for(const auto& row:facility.items)if(row.item_id==item)return true;
    }
    return false;
}
bool SceneManager::valid_mount(InstanceAddress address)const{
    if(!directory_.valid_address(address))return false;
    const auto& record=directory_.instances().at(address.instance_id);
    const auto* data=std::get_if<SurfaceInstanceData>(&record.data);
    return !data||!data->progress||build_scene(address.instance_id,true)!=nullptr;
}
InstanceData SceneManager::capture(uint64_t id)const{
    const auto it=scenes_.find(id);
    return it==scenes_.end()?directory_.instances().at(id).data:at(id).capture_data(tick_);
}
void SceneManager::start(nautilus_pose_sampler sampler,void* user,unsigned workers){
    require_idle();
    if(workers>64)throw std::invalid_argument("场景线程数超过上限");
    composer_.set_sampler(sampler,user);
    if(sampler)if(const auto address=rules_.choose_spawn(directory_)){
        if(!build_scene(address->instance_id,true))throw std::runtime_error("出生场景无法装配");
    }
    for(auto& [id,live]:scenes_)composer_.bind_sampler(*live);
    activate_permanent();
    executor_.reset();
    const auto cores=std::thread::hardware_concurrency();
    workers_=workers?workers:std::min(8u,cores>2?cores-1:2u);
}
void SceneManager::activate_permanent(){
    for(const auto& [id,mount]:directory_.mounts()){
        if(directory_.instances().at(id).activity==InstanceActivity::always&&!activate({mount.universe_id,id}))
            throw std::runtime_error("常驻场景无法装配");
    }
    check_permanent_=false;
}
void SceneManager::publish_organizations(OrganizationView organizations){
    // 权限更新只发布不可变快照，不向场景传递世界目录的引用。
    organizations_=std::move(organizations);
    for(auto& [id,instance]:scenes_)if(!busy(id))instance->set_organizations(organizations_);
}
void SceneManager::apply_asset_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only){
    require_idle();
    for(auto& [id,instance]:scenes_)instance->apply_asset_rules(root,change,next,validate_only);
}
std::vector<SceneManager::Changes> SceneManager::advance_local(double elapsed_ms){
    require_idle();
    if(workers_)throw std::logic_error("联机宿主必须使用异步调度");
    if(check_permanent_)activate_permanent();
    std::vector<Changes> batches;
    for(auto& [id,instance]:scenes_){
        auto entries=instance->run_frame(elapsed_ms);
        if(!entries.empty())batches.push_back({{directory_.mounts().at(id).universe_id,id},std::move(entries)});
    }
    return batches;
}
size_t SceneManager::schedule(){
    if(!workers_)throw std::logic_error("请先启动联机宿主");
    if(check_permanent_)activate_permanent();
    if(scenes_.empty())return 0;
    if(!executor_)executor_=std::make_unique<gamekit::simulation::Executor>(workers_);
    // 轮换每轮的起点，避免持续过载时编号靠后的场景总在队尾。
    auto current=scenes_.upper_bound(first_scene_);
    if(current==scenes_.end())current=scenes_.begin();
    first_scene_=current->first;
    size_t scheduled=0;
    for(size_t i=0;i<scenes_.size();++i){
        if(current==scenes_.end())current=scenes_.begin();
        auto& [id,instance]=*current++;
        // 过载只降低本场景的模拟速度，不积压补帧，也不允许并发写入同一场景。
        auto [it,inserted]=pending_.try_emplace(id);
        if(!inserted)continue;
        auto& job=it->second;
        job.output.address={directory_.mounts().at(id).universe_id,id};
        try{
            job.done=executor_->submit([scene=instance.get(),out=&job.output]{
                out->entries=scene->run_frame(simulation_step_ms);
            });
        }catch(...){pending_.erase(it);throw;}
        ++scheduled;
    }
    return scheduled;
}
std::vector<SceneManager::Changes> SceneManager::collect(bool wait){
    std::vector<Changes> completed;
    completed.reserve(pending_.size());
    for(auto it=pending_.begin();it!=pending_.end();){
        auto& job=it->second;
        if(!wait&&job.done.wait_for(std::chrono::seconds(0))!=std::future_status::ready){++it;continue;}
        // get 建立内存同步，之后宿主才可读写该场景。异常直接终止宿主，不发布故障帧。
        job.done.get();
        scenes_.at(it->first)->set_organizations(organizations_);
        completed.push_back(std::move(job.output));
        it=pending_.erase(it);
    }
    return completed;
}
}
