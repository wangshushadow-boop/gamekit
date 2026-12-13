#include "nautilus/ecs/world/surface_scene.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nautilus {
namespace {
// 展示文本一律使用 YAML 中的中文名；保留结尾零字节。
template<size_t N>
void copy_label(char (&out)[N],std::string_view value){
    if(value.size()>=N)throw std::length_error("家园名称超出客户端接口长度");
    std::copy(value.begin(),value.end(),out);
    out[value.size()]='\0';
}
}

bool SurfaceScene::construction_tool_equipped()const{
    const auto gear = inventory_system_.worn_for(player_actor().id,NAUTILUS_SLOT_MAIN_HAND);
    return gear && inventory_system_.gear_name(gear-1) == config_.industry.construction.construction_tool;
}

bool SurfaceScene::build_option(uint32_t kind,nautilus_build_option& out)const{
    const auto& home=config_.industry.construction;
    const auto* def=home.building(kind);
    if(!def)return false;
    out={kind,0,0,inventory_system_.owned_count(player_actor().id,home.kit_item(*def)),{}};
    const auto& roles=config_.items.inventory.roles;
    for(const auto& input:home.recipes.at(def->kit_recipe).inputs){
        if(input.item==roles.wood)out.wood=input.quantity;
        if(input.item==roles.stone)out.stone=input.quantity;
    }
    copy_label(out.name,def->name);
    return true;
}

bool SurfaceScene::home_process(uint32_t kind,nautilus_home_process& out)const{
    const auto& home=config_.industry.construction;
    out={};const auto* def=home.building(kind);
    if(!def||!def->production)return false;
    const auto& recipe=home.recipes.at(def->production->recipe);
    const auto& input=recipe.inputs.front();const auto& output=recipe.outputs.front();
    out.duration_s=std::ceil(recipe.duration_ms/config_.industry.production.speed)/1000.;
    out.input_count=input.quantity;out.output_count=output.quantity;
    const auto& consumable=config_.items.inventory.consumable;
    if(output.item==consumable.healing_item)out.heal_hp=consumable.healing_hp;
    copy_label(out.input_name,inventory_system_.item_display_name(input.item));
    copy_label(out.output_name,inventory_system_.item_display_name(output.item));
    return true;
}
}
