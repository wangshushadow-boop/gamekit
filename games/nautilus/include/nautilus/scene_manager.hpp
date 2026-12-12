#pragma once
#include "nautilus/scene_composer.hpp"
#include "nautilus/game_rules.hpp"
#include "gamekit/simulation/executor.hpp"
#include <future>

namespace nautilus {
// 世界目录保留定义和休眠快照，管理器独占活动实例和固定步调度。
class SceneManager {
public:
    SceneManager(const std::filesystem::path& root,WorldDirectory& directory,const GameRules& rules,
                 const uint64_t& tick,ItemIds ids,WorldEntities entities,const std::map<EntityId,WorldDrop>& drops)
        :root_(root),directory_(directory),rules_(rules),tick_(tick),ids_(std::move(ids)),entities_(std::move(entities)),drops_(drops),composer_(root){}
    SceneManager(const SceneManager&)=delete;
    SceneManager& operator=(const SceneManager&)=delete;
    bool activate(InstanceAddress address);
    bool deactivate(uint64_t id);
    struct Transfer {
        InstanceAddress source,destination;
        uint64_t character,player,session;
        bool local;
    };
    // 失败不切换路由。成功返回新会话号（无人控制时为 0）。
    std::optional<uint64_t> transfer(const Transfer& request);
    void sleep_if_idle(uint64_t id);
    bool set_activity(uint64_t id,InstanceActivity activity);
    bool contains_item(uint64_t item)const;
    bool valid_mount(InstanceAddress address)const;
    void start(nautilus_pose_sampler sampler,void* user,unsigned workers);
    struct Changes {InstanceAddress address;std::vector<AssetChange> entries;};
    std::vector<Changes> advance_local(double elapsed_ms);
    size_t schedule();
    std::vector<Changes> collect(bool wait);
    bool busy(uint64_t id)const noexcept{return pending_.contains(id);}
    bool idle()const noexcept{return pending_.empty();}
    void require_idle()const;
    void publish_organizations(const OrganizationDirectory& organizations);
    void apply_asset_rules(const std::filesystem::path& root,const std::string& path,bool validate_only);
    bool active(uint64_t id)const{return scenes_.contains(id);}
    size_t size()const noexcept{return scenes_.size();}
    SceneRuntime& at(uint64_t id){
        if(busy(id))throw std::logic_error("场景仍由工作线程持有");
        return *scenes_.at(id);
    }
    const SceneRuntime& at(uint64_t id)const{
        if(busy(id))throw std::logic_error("场景仍由工作线程持有");
        return *scenes_.at(id);
    }
    InstanceData capture(uint64_t id)const;
    template<class Visit> void for_each_active(Visit visit)const{
        for(const auto& [id,instance]:scenes_)visit(id);
    }
    nautilus_error enable_native_physics(){require_idle();return composer_.enable_native_physics(scenes_);}
    bool uses_native_physics()const noexcept{return composer_.uses_native_physics();}
    void apply_rules(const std::filesystem::path& root,const std::string& path,bool validate_only){
        require_idle();
        composer_.apply_rules(root,path,validate_only,scenes_,directory_);
    }
    nautilus_weather_state weather(const PlanetRecord& planet)const noexcept{return composer_.weather(planet,tick_);}
    const auto& generation_defaults()const noexcept{return composer_.generation_defaults();}
    void set_generation_defaults(std::array<PlanetGeneration,4> defaults){composer_.set_generation_defaults(std::move(defaults));}
private:
    // 仅在启动或显式停用常驻实例后重查目录。
    bool check_permanent_=true;
    void activate_permanent();
    std::unique_ptr<SceneRuntime> build_scene(InstanceAddress address,bool validate_only=false)const;
    const std::filesystem::path& root_;
    WorldDirectory& directory_;
    const GameRules& rules_;
    const uint64_t& tick_;
    ItemIds ids_;
    WorldEntities entities_;
    const std::map<EntityId,WorldDrop>& drops_;
    std::shared_ptr<const OrganizationDirectory> organizations_;
    SceneComposer composer_;
    ActiveScenes scenes_;
    struct Job {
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
