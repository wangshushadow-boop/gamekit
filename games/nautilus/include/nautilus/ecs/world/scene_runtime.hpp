#pragma once
#include "nautilus/spatial/scene_grid.hpp"
#include "nautilus/core/system_scheduler.hpp"
#include "nautilus/scene_message.hpp"
#include "nautilus/ecs/world/character_domain.hpp"
#include "nautilus/rules/organizations.hpp"
#include "nautilus/core/timing.hpp"
#include "gamekit/simulation/clock.hpp"
namespace nautilus {
struct ConfigChange;
using SceneFrame=gamekit::simulation::Frame;
class GameHost;
// 场景宿主只处理运行生命周期和关系提交。物理、坐标、战斗、生态等
// 由具体场景装配，通用接口不要求存在星球、地表或 Jolt。
class SceneRuntime {
public:
    virtual ~SceneRuntime()=default;
    virtual uint64_t tick()const noexcept=0;
    virtual uint64_t movement_ack(uint64_t session)const=0;
    const SceneIndex& cells()const noexcept{return cells_;}
    SceneKind kind()const noexcept{return kind_;}
    auto attributes(EntityId entity)const{return domain_.attributes(entity);}
    auto quest_requirements()const{return domain_.quest_requirements();}
protected:
    SceneRuntime(SceneKind kind,const std::filesystem::path& root,Config profile,ItemIds ids)
        :scheduler_(load_performance_config(root)),
         cells_(kind==SceneKind::surface?gamekit::spatial::Space{SphericalSpace{profile.radius}}
                                        :gamekit::spatial::Space{CartesianSpace{}},
                scheduler_.config().cell_m,scheduler_.config().spatial_index),
         domain_(root,std::move(profile),std::move(ids)),kind_(kind){}
    SystemScheduler scheduler_;
    SceneIndex cells_;
    CharacterDomain domain_;
private:
    friend class GameHost;
    friend class SceneManager;
    std::vector<SceneMessage> inbox_;
    bool post(SceneMessage message);
    void discard(uint64_t session);
    void drain();
    int32_t dispatch(const SceneMessage& message);
    virtual int32_t execute(const SceneMessage& message)=0;
    gamekit::simulation::Clock scene_clock_{simulation_hz,catch_up_steps};
    void reset_clock()noexcept{scene_clock_.reset();}
    CharacterData capture_character(uint64_t id)const{return domain_.capture(id);}
    bool grant_starter_items(uint64_t id){return domain_.grant_starter_items(id);}
    std::vector<AssetChange> observe(const std::function<void()>& execute){return domain_.observe(execute);}
    void apply_asset_rules(const std::filesystem::path& root,const ConfigChange& change,const Config& next,bool validate_only){
        domain_.apply_rules(root,change,next,validate_only);
    }
    virtual void apply_motion(const Config&)noexcept{}
    virtual void set_organizations(OrganizationView snapshot)=0;
    std::vector<AssetChange> run_frame(double elapsed_ms){
        // 连续输入按帧接收，运动和 AI 按本实例实际取得的步数推进。
        const auto frame=scene_clock_.advance(elapsed_ms);
        return observe([&]{drain();advance(frame);});
    }
    const SceneKind kind_;
    virtual void advance(const SceneFrame& frame)=0;
    virtual bool has_residents()const noexcept=0;
    virtual InstanceData active_data()const=0;
    virtual InstanceData capture_data(uint64_t tick)const=0;
    virtual ScenePlacement character_placement(uint64_t character)const=0;
    virtual bool relocate_character(uint64_t character,Vec3 position)=0;
    virtual ControllerKind character_controller(uint64_t character)const=0;
    // 尚未发布的目标副本只在本次串行交接中存在。失败时一起撤销运行壳和资产。
    bool stage(uint64_t id,const CharacterData& data,const std::optional<ScenePlacement>& pose,ControllerKind kind){
        if(!domain_.create(id,data.entity_id,&data))return false;
        try{
            if(mount_character(id,pose,kind))return true;
        }catch(...){
            unmount_character(id);
            domain_.destroy(id);
            throw;
        }
        domain_.destroy(id);
        return false;
    }
    void retire(uint64_t id){
        if(!unmount_character(id)||!domain_.destroy(id))throw std::logic_error("角色与场景驻留关系不一致");
    }
    virtual bool mount_character(uint64_t character,const std::optional<ScenePlacement>& placement,ControllerKind kind)=0;
    virtual bool unmount_character(uint64_t character)noexcept=0;
    virtual uint64_t take_control(uint64_t character,uint64_t player)=0;
    virtual bool release_control(uint64_t session,ControllerKind next)=0;
    virtual bool set_controller(uint64_t character,ControllerKind kind)=0;
    virtual void bind_local(uint64_t session)=0;
};
}
