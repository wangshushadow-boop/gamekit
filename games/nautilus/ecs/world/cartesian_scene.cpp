#include "nautilus/ecs/world/cartesian_scene.hpp"
#include "gamekit/actor/registry.hpp"
#include "gamekit/movement/motion.hpp"
#include <stdexcept>

namespace nautilus {
namespace {
bool valid_directions(SceneKind kind,Vec3 movement,Vec3 facing)noexcept{
    const bool plane=kind==SceneKind::interior||kind==SceneKind::dungeon;
    return (kind==SceneKind::space||(plane&&movement.y==0))&&
        valid_input_direction(movement)&&valid_input_direction(facing);
}

// 非地表实例共享驻留、控制、存档和固定步。只接受基础平移，不虚构地表战斗结果。
class CartesianScene final:public SceneRuntime {
    struct Resident : gamekit::actor::Runtime {
        CartesianPose pose;
        uint64_t sequence=0,ack=0;
        Vec3 movement{};
        void reset_input()noexcept{sequence=ack=0;movement={};}
    };
    gamekit::actor::Registry<Resident> residents_;
    // 角色编号属于持久域，注册表与空间网格统一按实体编号寻址。
    gamekit::actor::ActorId entity(uint64_t character)const noexcept{
        const auto* state=domain_.find(character);
        return state?state->actor:0;
    }
    const Resident& resident(uint64_t character)const{
        const auto* actor=residents_.find(entity(character));
        if(!actor)throw std::logic_error("角色未驻留");
        return *actor;
    }
    uint64_t last_session_=0,tick_=0;
    double speed_;
public:
    CartesianScene(SceneKind kind,const std::filesystem::path& root,const Config& config,ItemIds ids)
        :SceneRuntime(kind,root,config,std::move(ids)),speed_(config.sprint_speed){}
    CartesianControl control(uint64_t session)const{
        if(const auto* actor=residents_.find_by_session(session))return {actor->ack,speed_,actor->movement};
        throw std::logic_error("实例会话不存在");
    }
private:
    uint64_t tick()const noexcept override{return tick_;}
    uint64_t movement_ack(uint64_t session)const override{return control(session).ack;}
    bool has_residents()const noexcept override{return residents_.size()!=0;}
    InstanceData active_data()const override{return {};}
    InstanceData capture_data(uint64_t)const override{return {};}
    void set_organizations(OrganizationView)override{}
    void apply_motion(const Config& config)noexcept override{speed_=config.sprint_speed;}
    ScenePlacement character_placement(uint64_t id)const override{return resident(id).pose;}
    bool relocate_character(uint64_t id,Vec3 position)override{
        auto* actor=residents_.find(entity(id));
        if(!actor||!CartesianPose{position}.valid())return false;
        cells_.put(actor->id,position,Layer::actor);
        actor->pose.position=position;
        actor->movement={};
        return true;
    }
    ControllerKind character_controller(uint64_t id)const override{return resident(id).controller().kind;}
    bool mount_character(uint64_t id,const std::optional<ScenePlacement>& placement,ControllerKind controller)override{
        CartesianPose pose;
        if(placement){
            auto* value=std::get_if<CartesianPose>(&*placement);
            if(!value||!value->valid())return false;
            pose=*value;
        }
        const auto actor=entity(id);
        if(!residents_.append({{actor,{controller}},pose}))return false;
        cells_.put(actor,pose.position,Layer::actor);
        return true;
    }
    bool unmount_character(uint64_t id)noexcept override{
        const auto actor=entity(id);
        if(!residents_.erase(actor))return false;
        cells_.erase(actor);
        return true;
    }
    bool set_controller(uint64_t id,ControllerKind next)override{
        return residents_.assign(entity(id),next);
    }
    uint64_t take_control(uint64_t id,uint64_t player)override{
        const auto actor=entity(id);
        if(last_session_==UINT64_MAX||!residents_.acquire(actor,player,last_session_+1))return 0;
        residents_.find(actor)->reset_input();
        return ++last_session_;
    }
    bool release_control(uint64_t session,ControllerKind next)override{
        auto* actor=residents_.find_by_session(session);
        if(!actor||!residents_.release(actor->id,session,next))return false;
        actor->reset_input();
        return true;
    }
    void bind_local(uint64_t session)override{
        if(session)throw std::logic_error("本地视图只支持地表");
    }
    int32_t execute(const SceneMessage& message)override{
        const auto& b=message.binding;
        auto* actor=residents_.find(entity(b.character_id));
        if(!actor||!b.session||actor->controller().session!=b.session||
           actor->controller().player_id!=b.player_id||message.sequence<=actor->sequence)return NAUTILUS_DENIED;
        const auto* input=std::get_if<input::Command>(&message.body);
        if(!input)return NAUTILUS_DENIED;
        const auto* move=std::get_if<input::Move>(input);
        const auto* stop=std::get_if<input::Cancel>(input);
        if(move){
            const auto result=validate_cartesian_move(kind(),*move);
            if(result!=NAUTILUS_OK)return result;
        }else if(!stop||!stop->continuous)return NAUTILUS_DENIED;

        // 宿主派发顺序与客户端移动序号独立，迟到的移动或取消都不能覆盖新速度。
        const auto serial=move?move->serial:stop->serial;
        if(serial<=actor->ack)return NAUTILUS_STALE_REVISION;
        actor->sequence=message.sequence;
        actor->ack=serial;
        actor->movement=move?move->movement:Vec3{};
        if(move&&valid_unit(move->facing))actor->pose.forward=move->facing;
        return NAUTILUS_OK;
    }
    void advance(const SceneFrame& frame)override{
        tick_+=frame.steps;
        for(auto& r:residents_){
            auto next=r.pose;
            // 朝向已在收取输入时更新。追帧也逐步积分，保留与预测一致的舍入和边界判定。
            for(uint32_t i=0;i<frame.steps;++i)
                if(step_cartesian(kind(),speed_,r.movement,{},next)!=NAUTILUS_OK)break;
            cells_.put(r.id,next.position,Layer::actor);
            r.pose=next;
        }
    }
};
}
int32_t validate_cartesian_move(SceneKind kind,const input::Move& move)noexcept{
    if(!move.continuous||move.action||move.flags||move.target)return NAUTILUS_DENIED;
    if(!move.serial||!valid_directions(kind,move.movement,move.facing))return NAUTILUS_INVALID_ARGUMENT;
    return NAUTILUS_OK;
}
nautilus_error step_cartesian(SceneKind kind,double speed_mps,Vec3 movement,Vec3 facing,CartesianPose& pose)noexcept{
    if(!std::isfinite(speed_mps)||speed_mps<0||!pose.valid()||!valid_directions(kind,movement,facing))
        return NAUTILUS_INVALID_ARGUMENT;
    const auto step=gamekit::movement::integrate(scale(movement,speed_mps),{},motion_step_s);
    if(valid_unit(facing))pose.forward=facing;
    const CartesianPose next{add(pose.position,step.delta),pose.forward};
    if(next.valid())pose=next;
    return NAUTILUS_OK;
}
CartesianControl cartesian_control(const SceneRuntime& scene,uint64_t session){
    return dynamic_cast<const CartesianScene&>(scene).control(session);
}
std::unique_ptr<SceneRuntime> make_cartesian_scene(SceneKind kind,const std::filesystem::path& root,ItemIds ids){
    return std::make_unique<CartesianScene>(kind,root,load_game_config(root),std::move(ids));
}
}
