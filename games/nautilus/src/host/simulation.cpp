#include "nautilus/game_host.hpp"
#include <cmath>
#include <stdexcept>

namespace nautilus {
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
}
