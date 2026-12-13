#include "nautilus/business/simulation/characters.hpp"
#include <yaml-cpp/yaml.h>
#include <cmath>
#include <stdexcept>

namespace nautilus::business::simulation::characters {
namespace prof=gamekit::profession;

bool can_control(const WorldDirectory& directory,ControlAccess access,uint64_t player,uint64_t character)noexcept{
    return directory.players().contains(player)&&directory.characters().contains(character)&&
        (access==ControlAccess::any||(access==ControlAccess::owned&&directory.character_owner(character)==player));
}

uint64_t choose_character(const WorldDirectory& directory,uint64_t player)noexcept{
    // 自动登录只选归属角色，开放控制也不替玩家选取其他人的角色。
    for(const auto& [id,owner]:directory.character_owners())if(owner==player)return id;
    return 0;
}

std::optional<LifeState> life_state(double hp,double rescue_remaining_s)noexcept{
    if(!std::isfinite(hp)||hp<0||!std::isfinite(rescue_remaining_s)||rescue_remaining_s<0)return {};
    if(hp>0)return LifeState::alive;
    return rescue_remaining_s>0?LifeState::downed:LifeState::dead;
}

std::optional<CharacterView> control_view(const WorldDirectory& directory,ControlAccess access,uint64_t player,
        uint64_t character,const CharacterData& data,double rescue_remaining_s)noexcept{
    const auto record=directory.characters().find(character);
    if(record==directory.characters().end()||record->second.entity_id!=data.entity_id)return {};
    const auto state=life_state(data.hp,rescue_remaining_s);
    if(!state||(data.stamina&&(!std::isfinite(*data.stamina)||*data.stamina<0)))return {};
    return CharacterView{character,data.entity_id,directory.character_owner(character),data.hp,data.stamina,*state,
        *state==LifeState::alive&&can_control(directory,access,player,character)};
}

bool can_rescue(const CharacterView& rescuer,const CharacterView& target)noexcept{
    return rescuer.eligible&&rescuer.life_state==LifeState::alive&&target.life_state==LifeState::downed&&
        rescuer.character_id!=target.character_id&&rescuer.entity_id!=target.entity_id;
}

bool can_respawn(LifeState state,double respawn_remaining_s)noexcept{
    return state==LifeState::dead&&respawn_remaining_s==0;
}

bool Service::practice(const WorldDirectory& directory,uint64_t character,prof::Definition definition,
                       int64_t amount,uint64_t serial){
    if(!directory.characters().contains(character)||amount<=0||!serial)return false;
    const auto key=std::pair{character,definition.id};
    const auto it=records_.find(key);
    if(it!=records_.end()){
        auto& row=it->second;
        if(serial<row.serial||row.skills.config(definition.id)->thresholds!=definition.thresholds)return false;
        if(serial==row.serial)return amount==row.amount;
        if(!row.skills.practice(definition.id,amount))return false;
        row.amount=amount;
        row.serial=serial;
        return true;
    }
    // 首次有效练习建立职业记录。失败时不留下零熟练度的空记录。
    try{
        prof::ProfessionSet skills({std::move(definition)});
        if(!skills.learn(key.second)||!skills.practice(key.second,amount))return false;
        return records_.emplace(key,Record{std::move(skills),amount,serial}).second;
    }catch(const std::invalid_argument&){return false;}
}

std::optional<prof::Progress> Service::progress(uint64_t character,uint64_t profession)const noexcept{
    const auto it=records_.find({character,profession});
    return it==records_.end()?std::nullopt:it->second.skills.progress(profession);
}

void Service::erase(uint64_t character){
    records_.erase(records_.lower_bound({character,0}),records_.upper_bound({character,UINT64_MAX}));
}

bool Service::valid_for(const WorldDirectory& directory)const noexcept{
    for(const auto& [key,row]:records_)if(!directory.characters().contains(key.first))return false;
    return true;
}

YAML::Node Service::save()const{
    YAML::Node result(YAML::NodeType::Sequence);
    for(const auto& [key,record]:records_){
        YAML::Node row;
        row["character_id"]=key.first;
        row["profession_id"]=key.second;
        row["thresholds"]=record.skills.config(key.second)->thresholds;
        row["proficiency"]=record.skills.progress(key.second)->proficiency;
        row["amount"]=record.amount;
        row["serial"]=record.serial;
        result.push_back(row);
    }
    return result;
}

bool Service::restore(const YAML::Node& rows){
    if(!rows.IsSequence())return false;
    decltype(records_) candidate;
    try{
        for(const auto& row:rows){
            if(!row.IsMap()||row.size()!=6)return false;
            const auto character=row["character_id"].as<uint64_t>(),id=row["profession_id"].as<uint64_t>();
            const auto points=row["proficiency"].as<int64_t>(),amount=row["amount"].as<int64_t>();
            const auto serial=row["serial"].as<uint64_t>();
            auto thresholds=row["thresholds"].as<std::vector<int64_t>>();
            if(!character||!serial||points<=0||amount<=0||thresholds.empty()||
               (amount>points&&points!=thresholds.back()))return false;
            prof::ProfessionSet skills({{id,thresholds}});
            if(!skills.restore({{id,{std::move(thresholds),points}}}))return false;
            if(!candidate.emplace(std::pair{character,id},Record{std::move(skills),amount,serial}).second)return false;
        }
    }catch(const YAML::Exception&){return false;}
    catch(const std::invalid_argument&){return false;}
    records_.swap(candidate);
    return true;
}
} // namespace nautilus::business::simulation::characters
