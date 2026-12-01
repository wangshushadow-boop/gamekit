#include "nautilus/nautilus_game.hpp"
#include <cmath>
#include <algorithm>
namespace nautilus {
nautilus_save_header Game::save() const {
    const auto p=snapshot();
    return {p.actors[0].p,p.actors[0].f,p.actors[0].hp,p.friendship,1,p.berries,p.bush_count,0};
}
bool Game::restore_initial(const nautilus_save_header& s,std::span<const nautilus_bush> bushes){
    const auto current=characters_.get_snapshot(actors_[0].id);
    if(tick_||berries()||!current||s.version!=1||s.reserved||s.bush_count!=bushes.size()||
       bushes.empty()||bushes.size()>4096||s.friendship>9007199254740991ULL||!valid_pose({s.p,s.f})||
       !std::isfinite(s.hp)||s.hp<=0||s.hp>current.value.effective_attributes.max_health)return false;
    const auto delta=static_cast<float>(s.hp-current.value.health);
    if(double(current.value.health)+delta<=0)return false;
    for(const auto& b:bushes)
        if(!valid_unit(b.p)||!std::isfinite(b.ready)||b.ready<0||b.ready>config_.regrow)return false;
    std::vector<nautilus_bush> copy(bushes.begin(),bushes.end());
    if(s.berries&&!add_berry(s.berries))return false;
    if(!characters_.apply_health_delta(actors_[0].id,delta))return false;
    actors_[0].pose={s.p,s.f};friendship_=s.friendship;bushes_=std::move(copy);
    return true;
}
}
