#include "nautilus/business/civilization/npc.hpp"
#include "nautilus/sphere.hpp"
#include <yaml-cpp/yaml.h>

namespace nautilus::business::civilization::npc {

bool Order::valid()const{
    if(!id||!count||!level||!strength)return false;
    if(duty==Duty::reinforcement)
        return !round&&target&&count<=64&&level<=100&&strength<=100&&!region_id&&!entrance;
    if(!round||count!=1||level!=1||strength!=1)return false;
    if(duty==Duty::work)return target&&region_id;
    return duty==Duty::boss&&!target&&!region_id&&!entrance;
}
const char* Order::definition()const{
    if(duty==Duty::work)return "nautilus_worker";
    if(duty==Duty::reinforcement)return "nautilus_officer";
    return "shell_guardian";
}
YAML::Node Order::save()const{
    YAML::Node n;
    n["duty"]=static_cast<uint32_t>(duty);
    n["id"]=id;n["round"]=round;n["target"]=target;
    n["count"]=count;n["level"]=level;n["strength"]=strength;
    n["region_id"]=region_id;n["entrance"]=entrance;
    return n;
}
Order Order::restore(const YAML::Node& n){
    if(!n.IsMap()||n.size()!=9)throw std::invalid_argument("NPC 指令字段无效");
    Order order{static_cast<Duty>(n["duty"].as<uint32_t>()),n["id"].as<uint64_t>(),n["round"].as<uint64_t>(),
        n["target"].as<uint64_t>(),n["count"].as<uint32_t>(),n["level"].as<uint32_t>(),n["strength"].as<uint32_t>(),
        n["region_id"].as<uint32_t>(),n["entrance"].as<uint32_t>()};
    if(!order.valid())throw std::invalid_argument("NPC 指令无效");
    return order;
}
IntentView choose_intent(const Order& order,Vec3 position,const Vec3* goal,double radius,bool can_attack,uint64_t tick){
    if(!goal)return {Behavior::idle,0,{},tick};
    if(order.duty!=Duty::work&&can_attack)return {Behavior::engage,order.target,{},tick};
    const bool work=order.duty==Duty::work;
    if(angular(position,*goal)*radius>(work?.75:1.5))
        return {Behavior::approach,order.target,toward(position,*goal),tick};
    return {work?Behavior::work:Behavior::guard,order.target,{},tick};
}

} // namespace nautilus::business::civilization::npc
