#pragma once
#include "nautilus/scene_types.hpp"
#include "nautilus/core/simulation_clock.hpp"
namespace nautilus {
class GameHost;
// 场景宿主只处理运行生命周期和关系提交。物理、坐标、战斗、生态等
// 由具体场景装配，通用接口不要求存在星球、地表或 Jolt。
class SceneRuntime {
public:
    virtual ~SceneRuntime()=default;
    SceneKind kind()const noexcept{return kind_;}
protected:
    explicit SceneRuntime(SceneKind kind):kind_(kind){}
private:
    friend class GameHost;
    friend class SceneManager;
    SimulationClock clock_;
    void run_frame(double elapsed_ms){
        const auto steps=clock_.accumulate(elapsed_ms);
        advance({elapsed_ms,steps,clock_.backlog(),clock_.dropped()});
    }
    const SceneKind kind_;
    virtual void advance(const SceneFrame& frame)=0;
    virtual bool has_residents()const noexcept=0;
    virtual SceneData definition()const=0;
    virtual SceneData capture_data(uint64_t tick)const=0;
    virtual ScenePlacement character_placement(uint64_t character)const=0;
    virtual ControllerKind character_controller(uint64_t character)const=0;
    // 仅宿主有权提交关系。具体运行壳不写角色域的驻留目录。
    virtual bool mount_character(uint64_t character,const std::optional<ScenePlacement>& placement,ControllerKind kind)=0;
    virtual bool unmount_character(uint64_t character)noexcept=0;
    virtual uint64_t take_control(uint64_t character,uint64_t player)=0;
    virtual bool release_control(uint64_t session,ControllerKind next)=0;
    virtual bool set_controller(uint64_t character,ControllerKind kind)=0;
    virtual void bind_local(uint64_t session)=0;
};
}
