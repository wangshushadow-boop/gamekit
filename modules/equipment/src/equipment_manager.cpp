#include "gamekit/equipment/equipment_manager.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace gamekit::equipment {
namespace {
using E = EquipmentError;
bool identifier(std::string_view id) {
    return !id.empty() && id.size()<=63 && std::all_of(id.begin(),id.end(),[](char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-';
    });
}
}
bool valid_layout(const Layout& layout){
    std::unordered_set<std::string> names;
    for(const auto& rule:layout){
        if(!identifier(rule.name)||!names.insert(rule.name).second||rule.categories.empty())return false;
        std::unordered_set<std::string> unique;
        for(const auto& c:rule.categories)if(!identifier(c)||!unique.insert(c).second)return false;
    }
    return !layout.empty();
}
bool valid_definition(const EquipmentDefinition& d) {
    if(d.schema_version!=1 || !identifier(d.id) || !identifier(d.item_definition_id) ||
       !identifier(d.slot)) return false;
    std::set<std::pair<std::string,ModifierOperation>> keys;
    for(const auto& m:d.modifiers) {
        if(!identifier(m.attribute) ||
           (m.operation!=ModifierOperation::add && m.operation!=ModifierOperation::multiply) ||
           !std::isfinite(m.value) || (m.operation==ModifierOperation::multiply && m.value<0) ||
           !keys.emplace(m.attribute,m.operation).second) return false;
    }
    return true;
}
namespace {
bool accepts(const Layout& layout,const std::string& slot,const std::string& category){
    for(const auto& r:layout)if(r.name==slot)
        return std::find(r.categories.begin(),r.categories.end(),category)!=r.categories.end();
    return false;
}
}
EquipmentError EquipmentManager::configure(Layout layout){
    if(!valid_layout(layout))return E::invalid_argument;
    if(!rows_.empty()){
        if(layout.size()!=layout_.size())return E::incompatible_slot;
        for(size_t i=0;i<layout.size();++i)
            if(layout[i].name!=layout_[i].name)return E::incompatible_slot;
    }
    for(const auto& [key,d]:definitions_)
        if(!accepts(layout,d.slot,categories_.at(key)))return E::incompatible_slot;
    layout_=std::move(layout);
    return E::none;
}
EquipmentError EquipmentManager::register_template(EquipmentDefinition d,std::string category){
    if(!valid_definition(d))return E::invalid_argument;
    auto key=d.item_definition_id;
    if(definitions_.contains(key)||std::any_of(definitions_.begin(),definitions_.end(),
        [&](const auto& x){return x.second.id==d.id;}))return E::duplicate_definition;
    if(!accepts(layout_,d.slot,category))return E::incompatible_slot;
    categories_.emplace(key,std::move(category));
    try{definitions_.emplace(key,std::move(d));}
    catch(...){categories_.erase(key);throw;}
    return E::none;
}
EquipmentError EquipmentManager::replace_template(EquipmentDefinition d,bool validate_only,
                                                   const std::function<bool()>& commit){
    auto it=definitions_.find(d.item_definition_id);
    if(!valid_definition(d)||it==definitions_.end()||d.id!=it->second.id||d.slot!=it->second.slot)
        return E::invalid_argument;
    if(commit&&!commit())return E::rejected;
    if(!validate_only)it->second=std::move(d);
    return E::none;
}
EquipmentError EquipmentManager::attach(uint64_t owner){
    if(!owner||layout_.empty())return E::invalid_argument;
    return rows_.try_emplace(owner,layout_.size()).second?E::none:E::already_attached;
}
EquipmentError EquipmentManager::detach(uint64_t owner){
    auto it=rows_.find(owner);
    if(it==rows_.end())return E::not_attached;
    for(const auto& e:it->second)if(e.item)return E::not_empty;
    rows_.erase(it);
    return E::none;
}
const EquipmentManager::Row* EquipmentManager::get_loadout(uint64_t owner)const noexcept{
    auto it=rows_.find(owner);
    return it==rows_.end()?nullptr:&it->second;
}
EquipmentError EquipmentManager::change(uint64_t owner,size_t index,Equipped incoming,bool occupied,const Commit& commit){
    auto it=rows_.find(owner);
    if(it==rows_.end())return E::not_attached;
    if(index>=layout_.size())return E::invalid_argument;
    auto& old=it->second[index];
    if(occupied&&!old.item)return E::slot_empty;
    if(!occupied&&old.item)return E::slot_occupied;
    const EquipmentDefinition* next=nullptr;
    if(incoming.item){
        auto def=definitions_.find(incoming.definition);
        if(def==definitions_.end())return E::unknown_definition;
        next=&def->second;
        if(next->slot!=layout_[index].name)return E::incompatible_slot;
        if(!used_.insert(incoming.item).second)return E::invalid_item;
    }else if(!occupied||!incoming.definition.empty())return E::invalid_item;
    try{
        if(commit&&!commit(next)){used_.erase(incoming.item);return E::rejected;}
    }catch(...){used_.erase(incoming.item);throw;}
    if(old.item)used_.erase(old.item);
    old=std::move(incoming);
    return E::none;
}
bool EquipmentManager::restore(Snapshot snapshot,EquipmentError* error){
    const auto finish=[error](EquipmentError code){
        if(error)*error=code;
        return code==E::none;
    };
    if(!rows_.empty()||layout_.empty())return finish(E::invalid_argument);
    std::unordered_set<uint64_t> ids;
    for(const auto& [owner,row]:snapshot){
        if(!owner||row.size()!=layout_.size())return finish(E::invalid_argument);
        for(size_t i=0;i<row.size();++i){
            const auto& e=row[i];
            if(!e.item&&e.definition.empty())continue;
            auto d=definitions_.find(e.definition);
            if(!e.item||!ids.insert(e.item).second||d==definitions_.end())return finish(E::invalid_item);
            if(d->second.slot!=layout_[i].name)return finish(E::incompatible_slot);
        }
    }
    rows_.swap(snapshot);
    used_.swap(ids);
    return finish(E::none);
}
}
