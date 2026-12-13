#include "gamekit/faction/faction.hpp"
#include <algorithm>
#include <stdexcept>

namespace gamekit::faction {

FactionRelations::FactionRelations(const std::vector<std::string>& factions,
                                   const std::vector<RelationRule>& rules) {
    if (factions.empty()) throw std::invalid_argument("empty faction list");
    for (const auto& id : factions) {
        if (id.empty() || std::any_of(id.begin(), id.end(), [](unsigned char c) { return c <= 32 || c == 127; }))
            throw std::invalid_argument("invalid faction id: " + id);
        if (!factions_.try_emplace(id).second)
            throw std::invalid_argument("duplicate faction: " + id);
    }

    // 双向规则拆为两个方向，和单向规则使用相同的冲突检查。
    const auto add = [&](const std::string& from, const std::string& to, Relation relation) {
        if (!factions_.at(from).emplace(to, relation).second)
            throw std::invalid_argument("duplicate faction relation: " + from + " -> " + to);
    };
    for (const auto& [source, target, relation, direction] : rules) {
        if (!contains(source) || !contains(target) || source == target)
            throw std::invalid_argument("invalid faction pair: " + source + " -> " + target);
        if (relation != Relation::neutral && relation != Relation::friendly && relation != Relation::hostile)
            throw std::invalid_argument("invalid faction relation: " + source + " -> " + target);
        if (direction != Direction::one_way && direction != Direction::both)
            throw std::invalid_argument("invalid faction direction: " + source + " -> " + target);
        add(source, target, relation);
        if (direction == Direction::both) add(target, source, relation);
    }
}

bool FactionRelations::contains(std::string_view id) const noexcept {
    return factions_.contains(id);
}

Relation FactionRelations::relation(std::string_view source, std::string_view target) const noexcept {
    const auto from = factions_.find(source);
    if (from == factions_.end()) return Relation::neutral;
    if (source == target) return Relation::friendly;
    // 构造时已校验所有目标，未登记的目标不会命中索引。
    const auto to = from->second.find(target);
    return to == from->second.end() ? Relation::neutral : to->second;
}

} // namespace gamekit::faction
