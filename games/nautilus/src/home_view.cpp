#include "nautilus/surface_scene.hpp"
#include <algorithm>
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
    return gear && inventory_system_.gear_name(gear-1) == config_.home.construction_tool;
}

bool SurfaceScene::build_option(uint32_t kind,nautilus_build_option& out)const{
    const auto* def=config_.home.building(kind);
    if(!def)return false;
    out={kind,def->wood,def->stone,inventory_system_.owned_count(player_actor().id,def->kit_item),{}};
    copy_label(out.name,def->name);
    return true;
}

bool SurfaceScene::home_process(uint32_t kind,nautilus_home_process& out)const{
    const auto& home=config_.home;
    out={};
    if(kind==NAUTILUS_FARMLAND){
        const auto& crop=home.crop;
        out.duration_s=crop.growth_s;
        out.input_count=1;
        out.output_count=crop.output_count;
        copy_label(out.input_name,inventory_system_.item_display_name(crop.seed_item));
        copy_label(out.output_name,inventory_system_.item_display_name(crop.output_item));
    }else if(kind==NAUTILUS_FURNACE){
        const auto& recipe=home.recipe;
        out.duration_s=recipe.duration_s;
        out.heal_hp=recipe.heal_hp;
        out.input_count=recipe.input_count;
        out.output_count=recipe.output_count;
        copy_label(out.input_name,inventory_system_.item_display_name(recipe.input_item));
        copy_label(out.output_name,inventory_system_.item_display_name(recipe.output_item));
    }else return false;
    return true;
}
}
