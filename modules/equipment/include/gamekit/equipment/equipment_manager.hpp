#pragma once
#include "equipment_types.hpp"
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace gamekit::equipment {
// 槽位及实例占用由本对象独占。回调只提交外部状态，不得重入或在失败时产生副作用。
class EquipmentManager {
public:
    using Row=std::vector<Equipped>;
    using Snapshot=std::unordered_map<uint64_t,Row>;
    using Commit=std::function<bool(const EquipmentDefinition*)>;
    EquipmentError configure(Layout layout);
    EquipmentError register_template(EquipmentDefinition definition,std::string category);
    EquipmentError replace_template(EquipmentDefinition definition,bool validate_only,
                                     const std::function<bool()>& commit={});
    EquipmentError attach(uint64_t owner);
    EquipmentError detach(uint64_t owner);
    const Row* get_loadout(uint64_t owner)const noexcept;
    EquipmentError change(uint64_t owner,size_t index,Equipped incoming,bool require_occupied,
                          const Commit& commit={});
    Snapshot capture()const{return rows_;}
    [[nodiscard]] bool restore(Snapshot snapshot,EquipmentError* error=nullptr);
private:
    Layout layout_;
    std::unordered_map<std::string,EquipmentDefinition> definitions_;
    std::unordered_map<std::string,std::string> categories_;
    Snapshot rows_;
    std::unordered_set<uint64_t> used_;
};
}
