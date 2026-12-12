#include "nautilus/cartesian_scene.hpp"
#include "gamekit/actor/registry.hpp"
#include "gamekit/movement/motion.hpp"

namespace nautilus {
namespace {
// 非地表实例共享驻留、控制、存档和固定步。只接受基础平移，不虚构地表战斗结果。
class CartesianScene final:public SceneRuntime {
    struct Resident : gamekit::actor::Runtime {
        CartesianPose pose;
        uint64_t sequence=0,ack=0;
        Vec3 velocity{};
        void reset_input()noexcept{sequence=ack=0;velocity={};}
    };
    gamekit::actor::Registry<Resident> residents_;
    // 角色编号属于持久域，注册表与空间网格统一按实体编号寻址。
    gamekit::actor::ActorId entity(uint64_t character)const noexcept{
        const auto* state=domain_.find(character);
        return state?state->actor:0;
    }
    const Resident& resident(uint64_t character)const{
        return residents_[residents_.index_of(entity(character)).value()];
    }
    uint64_t last_session_=0,tick_=0;
    double speed_;
public:
    CartesianScene(SceneKind kind,const std::filesystem::path& root,const Config& config,ItemIds ids)
        :SceneRuntime(kind,root,config,std::move(ids)),speed_(config.sprint_speed){}
private:
    uint64_t tick()const noexcept override{return tick_;}
    uint64_t movement_ack(uint64_t session)const override{
        for(const auto& r:residents_)if(session&&r.controller().session==session)return r.ack;
        throw std::logic_error("实例会话不存在");
    }
    bool has_residents()const noexcept override{return residents_.size()!=0;}
    InstanceData active_data()const override{return {};}
    InstanceData capture_data(uint64_t)const override{return {};}
    void set_organizations(std::shared_ptr<const OrganizationDirectory>)override{}
    ScenePlacement character_placement(uint64_t id)const override{return resident(id).pose;}
    ControllerKind character_controller(uint64_t id)const override{return resident(id).controller().kind;}
    bool mount_character(uint64_t id,const std::optional<ScenePlacement>& placement,ControllerKind controller)override{
        CartesianPose pose;
        if(placement){
            auto* value=std::get_if<CartesianPose>(&*placement);
            if(!value||!value->valid())return false;
            pose=*value;
        }
        const auto actor=entity(id);
        if(!actor||controller>ControllerKind::ai||residents_.index_of(actor))return false;
        residents_.append({{actor,{controller}},pose});
        cells_.put(actor,pose.position,Layer::actor);
        return true;
    }
    bool unmount_character(uint64_t id)noexcept override{
        const auto actor=entity(id);
        if(!residents_.index_of(actor))return false;
        residents_.erase(actor);
        cells_.erase(actor);
        return true;
    }
    bool set_controller(uint64_t id,ControllerKind next)override{
        return residents_.assign(entity(id),next);
    }
    uint64_t take_control(uint64_t id,uint64_t player)override{
        const auto actor=entity(id);
        if(last_session_==UINT64_MAX||!residents_.acquire(actor,player,last_session_+1))return 0;
        residents_[*residents_.index_of(actor)].reset_input();
        return ++last_session_;
    }
    bool release_control(uint64_t session,ControllerKind next)override{
        for(auto& r:residents_)if(r.controller().session==session){
            if(!residents_.release(r.id,session,next))return false;
            r.reset_input();
            return true;
        }
        return false;
    }
    void bind_local(uint64_t session)override{
        if(session)throw std::logic_error("本地视图只支持地表");
    }
    int32_t execute(const SceneMessage& message)override{
        const auto& b=message.binding;
        const auto index=residents_.index_of(entity(b.character_id));
        if(!index)return NAUTILUS_DENIED;
        auto& r=residents_[*index];
        if(!b.session||b.session!=r.controller().session||b.player_id!=r.controller().player_id||message.sequence<=r.sequence)return NAUTILUS_DENIED;
        r.sequence=message.sequence;
        const auto* input=std::get_if<input::Command>(&message.body);
        if(!input)return NAUTILUS_DENIED;
        if(const auto* stop=std::get_if<input::Cancel>(input)){
            if(stop->continuous){r.velocity={};r.ack=stop->serial;}
            return NAUTILUS_OK;
        }
        const auto* move=std::get_if<input::Move>(input);
        if(!move||!move->continuous||move->action||move->flags||move->target)return NAUTILUS_DENIED;
        if(!valid_input_direction(move->movement)||!valid_input_direction(move->facing))return NAUTILUS_INVALID_ARGUMENT;
        if(kind()!=SceneKind::space&&move->movement.y!=0)return NAUTILUS_INVALID_ARGUMENT;
        r.ack=move->serial;
        r.velocity=scale(move->movement,speed_);
        if(valid_unit(move->facing))r.pose.forward=move->facing;
        return NAUTILUS_OK;
    }
    void advance(const SceneFrame& frame)override{
        tick_+=frame.steps;
        for(auto& r:residents_){
            auto next=r.pose;
            const auto step=gamekit::movement::integrate(r.velocity,{},motion_step_s*frame.steps);
            next.position=gamekit::math::add(next.position,step.delta);
            if(next.valid()){
                cells_.put(r.id,next.position,Layer::actor);
                r.pose=next;
            }
        }
    }
};
}
std::unique_ptr<SceneRuntime> make_cartesian_scene(SceneKind kind,const std::filesystem::path& root,ItemIds ids){
    return std::make_unique<CartesianScene>(kind,root,load_config(root/"world.yaml"),std::move(ids));
}
}
