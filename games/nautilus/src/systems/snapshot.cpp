#include "nautilus/nautilus_game.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace nautilus {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> auto value(T result){require(bool(result),"Game Kit operation failed");return std::move(result.value);}
}
// 游戏 C ABI 的只读快照和有界事件消费，不参与玩法决策。
GameSnapshot Game::snapshot() const {
    GameSnapshot result{};
    static_cast<nautilus_snapshot&>(result)=snapshot_header();
    result.actors.resize(result.actor_count);
    read_actors(result.actors);
    return result;
}
void Game::read_actors(std::span<nautilus_actor> out) const {
    for(size_t i=0;i<actors_.size();++i){
        const auto& a=actors_[i];const auto s=value(characters_.get_snapshot(a.id));
        out[i]={a.pose.p,a.pose.f,a.id,s.health,s.effective_attributes.max_health,s.effective_attributes.attack,a.kind,a.mode,0};
    }
}
nautilus_snapshot Game::snapshot_header() const {
    nautilus_snapshot out{};
    out.actor_count=static_cast<uint32_t>(actors_.size());out.equipment_mask=equipment_mask();
    out.rock=rock_;out.home=home_;out.radius=config_.radius;out.height=player_actor().height_;out.swing=combat_state().melee_step_m_>0||action_system_.preparing_attack()?0.:action_system_.attack_remaining();
    const auto* idle=action_system_.entry_attack(inventory_system_.worn(0),false);
    out.swing_duration=action_system_.attack_remaining()>0&&!action_system_.preparing_attack()?combat_state().attack_windup_+combat_state().attack_recovery_:
        (idle?idle->windup_s+idle->active_s+idle->recovery_s:1.);
    out.dodge_phase=action_system_.dodge_elapsed()<0?-1.:std::clamp(action_system_.dodge_elapsed()/action_system_.dodge_duration(),0.,1.);
    out.tick=tick_;out.friendship=friendship_;out.berries=berries();out.stance=player_actor().stance_;out.message=message_;out.bush_count=static_cast<uint32_t>(bushes_.size());
    return out;
}
uint32_t Game::read_impacts(std::span<nautilus_impact> out){return combat_system_.read_impacts(out);}
uint32_t Game::read_events(std::span<nautilus_event> out){
    uint32_t written=0;while(written<out.size()&&!events_.empty()){out[written++]=events_.front();events_.pop_front();}return written;
}
}
