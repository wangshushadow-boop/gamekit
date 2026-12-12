#include "nautilus/ecs/systems/ability_system.hpp"
#include <yaml-cpp/yaml.h>
#include <algorithm>
#include <initializer_list>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
namespace nautilus {
namespace {
YAML::Node root_node(const std::filesystem::path& path,const char* key){
    const auto docs=YAML::LoadAllFromFile(path.string());
    if(docs.size()!=1||!docs[0].IsMap()||docs[0].size()!=2||docs[0]["schema_version"].as<uint32_t>()!=1||!docs[0][key].IsSequence())
        throw std::runtime_error("能力配置格式非法："+path.string());
    return docs[0][key];
}
void fields(const YAML::Node& row,std::initializer_list<const char*> keys){
    if(!row.IsMap()||row.size()!=keys.size())throw std::runtime_error("能力配置字段数量非法");
    for(const auto* key:keys)if(!row[key])throw std::runtime_error(std::string("能力配置缺少字段：")+key);
}
double positive(const YAML::Node& row,const char* key){
    const double value=row[key].as<double>();
    if(!std::isfinite(value)||value<=0||value>1000)throw std::runtime_error(std::string("能力数值非法：")+key);
    return value;
}
}
void AbilitySystem::load(const std::filesystem::path& root){
    AbilitySystem candidate;
    const auto rows=root_node(root/"templates/combat/movesets.yaml","movesets");
    for(const auto& row:rows){
        fields(row,{"id","primary","heavy","hit_type","gather"});
        MovesetDefinition m;
        m.id=row["id"].as<std::string>();m.primary=row["primary"].as<std::string>();m.heavy=row["heavy"].as<std::string>();
        const auto hit=row["hit_type"].as<std::string>();
        if(hit=="sweep")m.hit_type=HitType::sweep;
        else if(hit=="projectile")m.hit_type=HitType::projectile;
        else throw std::runtime_error("未知武器命中类型");
        m.gather=row["gather"].as<bool>();
        if(m.id.empty()||m.primary.empty()||candidate.moveset_id(m.id)|| (m.gather&&m.hit_type==HitType::projectile))
            throw std::runtime_error("动作集定义非法："+m.id);
        candidate.movesets_.push_back(std::move(m));
    }
    if(candidate.movesets_.empty())throw std::runtime_error("动作集为空");
    const auto innate=root_node(root/"templates/combat/innate.yaml","abilities");
    std::unordered_set<std::string> ids;
    for(const auto& row:innate){
        fields(row,{"actor_kind","id","hit_type","active_s","recovery_s","contact_range_m","damage_scale","impact_scale"});
        const auto kind=row["actor_kind"].as<std::string>();
        const uint32_t index=kind=="beast"?NAUTILUS_BEAST:kind=="rabbit"?NAUTILUS_RABBIT:kind=="player"?NAUTILUS_PLAYER:3;
        InnateAbility a;
        a.id=row["id"].as<std::string>();
        a.required_tags=action_tags::alive;
        if(index>=candidate.innate_.size()||a.id.empty()||!ids.insert(a.id).second||!candidate.innate_[index].id.empty()||row["hit_type"].as<std::string>()!="contact_charge")
            throw std::runtime_error("自身攻击能力定义非法");
        a.active_s=positive(row,"active_s");a.recovery_s=positive(row,"recovery_s");a.contact_range_m=positive(row,"contact_range_m");
        a.damage_scale=positive(row,"damage_scale");a.impact_scale=positive(row,"impact_scale");
        if(a.active_s<.02||a.recovery_s<.02||a.active_s+a.recovery_s>10||a.impact_scale>5)
            throw std::runtime_error("自身攻击能力时序非法");
        candidate.innate_[index]=std::move(a);
    }
    candidate.replace_actions(load_attack_definitions(root/"templates/combat/actions.yaml"));
    *this=std::move(candidate);
}
uint32_t AbilitySystem::moveset_id(std::string_view id) const noexcept{
    for(size_t i=0;i<movesets_.size();++i)if(movesets_[i].id==id)return static_cast<uint32_t>(i+1);
    return 0;
}
const MovesetDefinition* AbilitySystem::moveset(uint32_t index) const noexcept{
    return index&&index<=movesets_.size()?&movesets_[index-1]:nullptr;
}
const AttackDefinition* AbilitySystem::action_at(uint32_t index) const noexcept{
    return index&&index<=actions_.size()?&actions_[index-1]:nullptr;
}
AbilitySelection AbilitySystem::resolve(uint32_t kind,uint32_t set,bool heavy) const noexcept{
    if(const auto* m=moveset(set))return {action_at(heavy?m->heavy_index:m->primary_index),nullptr};
    if(!set&&!heavy&&kind<innate_.size()&&!innate_[kind].id.empty())return {nullptr,&innate_[kind]};
    return {};
}
const AttackDefinition* AbilitySystem::next(const AttackDefinition& action) const noexcept{return action_at(action.next_index);}
ActorAbilities AbilitySystem::bind(uint32_t kind,const std::array<AttackSource,2>& attacks)const{
    ActorAbilities result{kind,attacks,{}};
    auto grant=[&](const gamekit::ability::AbilityDefinition& definition,uint64_t source){
        if(!result.set.grant({definition,source}))throw std::logic_error("能力授予规则冲突");
    };
    if(const auto* innate=resolve(kind,0,false).innate)grant(*innate,body_source);
    for(const auto& binding:attacks){
        const auto* set=moveset(binding.moveset);
        if(!binding.source||!set)continue;
        for(auto entry:{set->primary_index,set->heavy_index})
            for(auto* action=action_at(entry);action;action=next(*action))grant(*action,binding.source);
    }
    return result;
}

void AbilitySystem::replace_actions(std::vector<AttackDefinition> actions){
    auto sets=movesets_;
    std::unordered_map<std::string,uint32_t> indices;
    for(size_t i=0;i<actions.size();++i){
        auto& action=actions[i];
        action.moveset_index=moveset_id(action.moveset);
        if(!action.valid()||action.cooldown_s||action.cooldown_group||action.max_charges||
           action.costs.size()>1||(!action.costs.empty()&&action.costs.front().resource!="stamina"))
            throw std::runtime_error("招式包含不支持的能力规则："+action.id);
        for(const auto& own:innate_)if(own.id==action.id)throw std::runtime_error("招式与固有能力编号重复："+action.id);
        if(!action.moveset_index||!indices.emplace(action.id,static_cast<uint32_t>(i+1)).second)
            throw std::runtime_error("动作集或动作 ID 无效："+action.id);
    }
    const auto index_of=[&](const std::string& id){
        if(id.empty())return uint32_t{0};
        const auto it=indices.find(id);
        if(it==indices.end())throw std::runtime_error("找不到动作："+id);
        return it->second;
    };
    for(auto& action:actions){
        action.next_index=index_of(action.next_action);
        if(action.next_index){
            const auto& next=actions[action.next_index-1];
            if(action.heavy||next.entry||next.heavy||next.moveset_index!=action.moveset_index)
                throw std::runtime_error("连击后继跨动作集或类型非法："+action.id);
        }
    }
    for(size_t i=0;i<sets.size();++i){
        auto& m=sets[i];
        m.primary_index=index_of(m.primary);m.heavy_index=index_of(m.heavy);
        const auto check=[&](uint32_t index,bool heavy){
            if(!index)return heavy;
            const auto& a=actions[index-1];
            return a.moveset_index==i+1&&a.entry&&a.heavy==heavy;
        };
        if(!m.primary_index||!check(m.primary_index,false)||!check(m.heavy_index,true))throw std::runtime_error("动作集入口非法："+m.id);
        // 禁止未声明入口，保证每个入口只来自显式能力配置。
        for(size_t j=0;j<actions.size();++j)if(actions[j].moveset_index==i+1&&actions[j].entry&&
            j+1!=m.primary_index&&j+1!=m.heavy_index)throw std::runtime_error("动作集存在未声明入口："+m.id);
    }
    // 沿已编译的索引验证所有动作可达，禁止循环和重复引用。
    std::vector<bool> reached(actions.size(),false);
    for(const auto& m:sets)for(auto index:{m.primary_index,m.heavy_index}){
        while(index){
            if(reached[index-1])throw std::runtime_error("连击循环或重复引用");
            reached[index-1]=true;
            index=actions[index-1].next_index;
        }
    }
    if(std::find(reached.begin(),reached.end(),false)!=reached.end())throw std::runtime_error("存在不可达动作");
    // 所有检查完成后再整体替换，调参失败不改变现有动作定义。
    movesets_.swap(sets);actions_.swap(actions);
}
}
