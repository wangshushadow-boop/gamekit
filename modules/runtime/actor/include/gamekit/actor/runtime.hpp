#pragma once
#include "gamekit/actor/controller.hpp"

namespace gamekit::actor {
// 编号 0 仅供未注册的独立对象使用。业务组件由宿主在派生类型中定义。
struct Runtime {
    const ActorId id;
    Runtime(ActorId identity=0,ControllerBinding binding={}) noexcept:id(identity),binding_(binding){}

    bool present() const noexcept {return id!=0;}
    const ControllerBinding& controller() const noexcept {return binding_;}
    bool player_controlled() const noexcept {return binding_.kind==ControllerKind::player;}
    bool ai_controlled() const noexcept {return binding_.kind==ControllerKind::ai;}

private:
    template<class> friend class Registry;
    ControllerBinding binding_;
};
}
