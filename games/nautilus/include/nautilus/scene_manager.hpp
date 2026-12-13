#include "nautilus/rules/config_document.hpp"
#pragma once
#include "nautilus/business/simulation/scene_travel.hpp"
#include "nautilus/scene_composer.hpp"
#include "nautilus/rules/game_rules.hpp"
#include "gamekit/simulation/executor.hpp"
#include <future>

namespace nautilus {
struct ConfigChange;
// 世界目录保留定义和休眠快照，管理器独占活动实例和固定步调度。
class SceneManager {
public:
    SceneManager(const std::filesystem::path& root,const ConfigDocuments& documents,WorldDirectory& directory,const GameRules& rules,
                 const uint64_t& tick,ItemIds ids,WorldEntities entities,const std::map<EntityId,WorldDrop>& drops)
        :root_(root),documents_(documents),directory_(directory),rules_(rules),tick_(tick),ids_(std::move(ids)),entities_(std::move(entities)),drops_(drops),composer_(rules.config().types){}
    SceneManager(const SceneManager&)=delete;
    SceneManager& operator=(const SceneManager&)=delete;
    void on_surface_activation(std::function<void(SurfaceScene&)> apply){apply_ground_=std::move(apply);}
    bool activate(InstanceAddress address);
    bool deactivate(uint64_t id);
    // 合并已提交且旧挂载已移除。无需再为旧地表分配休眠快照。
    void retire_merged_surface(uint64_t id);
    void sleep_if_idle(uint64_t id);
    bool set_activity(uint64_t id,InstanceActivity activity);
    bool contains_item(uint64_t item)const;
    bool valid_mount(InstanceAddress address)const;
    void start(nautilus_pose_sampler sampler,void* user,unsigned workers);
    struct Changes {InstanceAddress address;std::vector<AssetChange> entries;};
    std::vector<Changes> advance_local(double elapsed_ms);
    size_t schedule();
    std::vector<Changes> collect(bool wait);
    // 故障帧仍持有写权限，只有重建宿主才能恢复访问。
    bool busy(uint64_t id)const noexcept{return local_frame_||pending_.contains(id);}
    bool idle()const noexcept{return !local_frame_&&pending_.empty();}
    void require_idle()const;
    void publish_organizations(OrganizationView organizations);
    void apply_asset_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only);
    bool active(uint64_t id)const{return scenes_.contains(id);}
    size_t size()const noexcept{return scenes_.size();}
    SceneRuntime& at(uint64_t id){
        if(busy(id))throw std::logic_error("场景尚未交还写权限");
        return *scenes_.at(id);
    }
    const SceneRuntime& at(uint64_t id)const{
        if(busy(id))throw std::logic_error("场景尚未交还写权限");
        return *scenes_.at(id);
    }
    InstanceData capture(uint64_t id)const;
    template<class Visit> void for_each_active(Visit visit)const{
        for(const auto& [id,instance]:scenes_)visit(id);
    }
    nautilus_error enable_native_physics(){require_idle();return composer_.enable_native_physics(scenes_);}
    bool uses_native_physics()const noexcept{return composer_.uses_native_physics();}
    void apply_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,const PlanetTypes& types,bool validate_only){
        require_idle();
        composer_.apply_rules(root,change,next,types,validate_only,scenes_,directory_);
    }
    nautilus_weather_state weather(const PlanetRecord& planet)const noexcept{return composer_.weather(planet,tick_);}
private:
    std::function<void(SurfaceScene&)> apply_ground_;
    friend class GameHost;
    using TransferPlan=business::simulation::scene_travel::TransferPlan;
    std::optional<std::vector<InstanceBinding>> commit_transfer(const TransferPlan&);

    // 仅在启动或显式停用常驻实例后重查目录。
    bool check_permanent_=true;
    void activate_permanent();
    std::unique_ptr<SceneRuntime> build_scene(uint64_t instance,bool validate_only=false)const;
    const std::filesystem::path& root_;
    const ConfigDocuments& documents_;
    WorldDirectory& directory_;
    const GameRules& rules_;
    const uint64_t& tick_;
    ItemIds ids_;
    WorldEntities entities_;
    const std::map<EntityId,WorldDrop>& drops_;
    OrganizationView organizations_;
    SceneComposer composer_;
    ActiveScenes scenes_;
    bool local_frame_=false;
    struct Job {
        enum class State {running,ready,failed};
        State state=State::running;
        Changes output;
        std::future<void> done;
    };
    // 逆序析构，先等待工作线程退出，再销毁任务槽及场景实例。
    std::map<uint64_t,Job> pending_;
    uint64_t first_scene_=0;
    unsigned workers_=0;
    std::unique_ptr<gamekit::simulation::Executor> executor_;
};
}
