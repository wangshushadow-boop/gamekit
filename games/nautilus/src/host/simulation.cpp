#include "nautilus/game_host.hpp"
#include "nautilus/world_services.hpp"
#include <cmath>
#include <stdexcept>

namespace nautilus {
nautilus_error GameHost::submit_input(int32_t walk,int32_t steer,uint32_t flags,uint32_t action,uint64_t locked_id){
    return local_?local_surface().submit_input(walk,steer,flags,action,locked_id):NAUTILUS_DENIED;
}
uint32_t GameHost::update(double elapsed_ms){
    if(!std::isfinite(elapsed_ms)||elapsed_ms<0)return 0;
    // 实例可在半步时激活，不能用宿主步数替代实例自己的累计时间。
    services_->prepare_battles();
    auto batches=scenes_.advance_local(elapsed_ms);
    const auto steps=clock_.advance(elapsed_ms).steps;
    tick_+=steps;
    if(steps)advance_services();
    simulation_transactions_.clear();
    for(auto& batch:batches)record_changes(batch.address,std::move(batch.entries));
    return steps;
}

void GameHost::pause_local(){
    if(!local_)return;
    auto& surface=local_surface();
    surface.pause();
    // 暂停只丢弃独占时钟的余量，不重置同场其他玩家或其他实例的进度。
    if(surface.multiplayer())return;
    surface.reset_clock();
    if(scenes_.size()==1)clock_.reset();
}
void GameHost::start_host(const std::filesystem::path& root,nautilus_pose_sampler sampler,void* user,unsigned workers){
    if(local_)throw std::logic_error("本地视图不能作为权威宿主");
    root_=root;
    scenes_.start(sampler,user,workers);
}

size_t GameHost::schedule_host(){
    services_->prepare_battles();
    const auto count=scenes_.schedule();
    // 忙碌实例跳过本轮，世界仍前进一个调度步。
    ++tick_;
    advance_services();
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
}
