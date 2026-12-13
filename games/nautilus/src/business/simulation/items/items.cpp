#include "nautilus/business/simulation/items.hpp"
#include "nautilus/nautilus_api.h"
#include <algorithm>
#include <map>

namespace nautilus::business::simulation::items {
namespace inv=gamekit::inventory;
using E=inv::InventoryError;

inv::Result<InventoryPlan> plan_items(const InventoryView& view,Changes changes,uint64_t expected_revision,
    const Lookup& lookup){
    if(!view.owner||view.revision!=expected_revision)return {E::invalid_argument};
    std::map<std::string_view,uint64_t> remaining;
    for(const auto& row:changes.consume)if(row.quantity)remaining[row.definition]+=row.quantity;
    if(remaining.empty()&&!changes.deliver)return {E::invalid_argument};
    inv::ItemDefinition product;
    if(changes.deliver){
        if(!lookup||!changes.deliver->quantity)return {E::invalid_argument};
        auto definition=lookup(changes.deliver->definition);
        if(!definition)return {definition.error};
        product=std::move(definition.value);
    }

    InventoryPlan plan{view.owner,view.revision,{},{}};
    uint64_t preferred=0,fallback=0;
    auto capacity=E::slots_full;
    for(const auto& bag:view.bags){
        uint64_t weight=bag.max_weight_g-bag.weight_g;
        uint64_t slots=bag.max_slots-bag.items.size(),space=0;
        for(const auto& row:bag.items){
            auto left=row.quantity;
            const auto it=remaining.find(row.definition_id);
            if(it!=remaining.end()&&it->second&&row.available_quantity()){
                // 保留量仍占格、占重。先汇总同名用料，避免两次选中同一堆。
                const auto count=static_cast<uint32_t>(std::min<uint64_t>(it->second,row.available_quantity()));
                plan.debits.push_back({bag.id,row.id,count});
                it->second-=count;
                left-=count;
                if(changes.deliver){
                    const auto material=lookup(row.definition_id);
                    if(!material)return {material.error};
                    weight+=uint64_t(count)*material.value.unit_weight_g;
                    if(!left)++slots;
                }
            }
            if(changes.deliver&&left&&row.definition_id==product.id)space+=product.max_stack-left;
        }
        if(!changes.deliver)continue;
        // 先在扣料后的空间验证容量。沿用原背包偏好，同类未满堆优先，同级按背包顺序。
        const auto count=changes.deliver->quantity;
        if(uint64_t(count)*product.unit_weight_g>weight)capacity=E::weight_limit;
        else if(count>space+slots*product.max_stack)capacity=E::slots_full;
        else if(bag.can_stack(product)){
            if(!preferred)preferred=bag.id;
        }else if(!fallback)fallback=bag.id;
    }
    for(const auto& [definition,count]:remaining)if(count)return {E::insufficient_quantity};
    if(changes.deliver){
        if(!preferred&&!fallback)return {capacity};
        plan.delivery=Delivery{preferred?preferred:fallback,std::move(product.id),changes.deliver->quantity};
    }
    return {E::none,std::move(plan)};
}

bool can_equip(const inv::ItemInstance& item,uint32_t slot,int32_t target_slot)noexcept{
    return item.id&&item.quantity==1&&!item.locked_quantity&&slot<NAUTILUS_SLOT_COUNT&&
        (target_slot==-1||target_slot==static_cast<int32_t>(slot));
}

bool bind_quickslot(std::span<uint64_t> slots,uint32_t index,uint64_t item,uint32_t equipment_slot){
    if(index>=slots.size())return false;
    if(item){
        if(equipment_slot!=NAUTILUS_SLOT_MAIN_HAND&&equipment_slot!=NAUTILUS_SLOT_OFF_HAND)return false;
        std::replace(slots.begin(),slots.end(),item,uint64_t{0});
    }
    slots[index]=item;
    return true;
}

} // namespace nautilus::business::simulation::items
