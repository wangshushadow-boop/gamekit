#pragma once
#include <cstdint>
namespace gamekit::actor {
using ActorId=uint64_t;
enum class ControllerKind:uint8_t {none,ai,player};

// 驻留和控制分开。只有当前会话能交还控制权，旧会话不能接管新绑定。
struct ControllerBinding {
    ControllerKind kind=ControllerKind::ai;
    uint64_t player_id=0,session=0;
    bool valid()const noexcept{
        if(kind==ControllerKind::player)return player_id&&session;
        return (kind==ControllerKind::none||kind==ControllerKind::ai)&&!player_id&&!session;
    }
private:
    template<class> friend class Registry;
    bool acquire(uint64_t player,uint64_t token) noexcept {
        if(!player||!token||kind==ControllerKind::player||session)return false;
        *this={ControllerKind::player,player,token};
        return true;
    }
    bool release(uint64_t token,ControllerKind next) noexcept {
        if(!token||session!=token||kind!=ControllerKind::player||next>ControllerKind::ai)return false;
        *this={next};
        return true;
    }
    bool assign(ControllerKind next) noexcept {
        if(kind==ControllerKind::player||session||next>ControllerKind::ai)return false;
        *this={next};
        return true;
    }
};

struct Runtime {
    // 已发布行只能通过注册表更换身份，整行赋值也不能绕开索引。
    const ActorId id=0;
    Runtime(ActorId identity=0,ControllerBinding binding={}) noexcept:id(identity),binding_(binding){}
    const ControllerBinding& controller()const noexcept{return binding_;}
    bool player_controlled()const noexcept{return binding_.kind==ControllerKind::player;}
    bool ai_controlled()const noexcept{return binding_.kind==ControllerKind::ai;}
    bool present()const noexcept{return id!=0;}
private:
    template<class> friend class Registry;
    ControllerBinding binding_;
};
}
