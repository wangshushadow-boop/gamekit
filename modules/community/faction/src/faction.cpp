#include "gamekit/faction/faction.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace gamekit::faction {

FactionRelations::FactionRelations(const std::vector<std::string>& factions,
                                   std::vector<RelationRule> rules)
    : rules_(std::move(rules)) {
    if (factions.empty()) throw std::invalid_argument("empty faction list");
    for (const auto& id : factions) {
        if (id.empty() || std::any_of(id.begin(), id.end(), [](unsigned char c) { return c <= 32 || c == 127; }))
            throw std::invalid_argument("invalid faction id: " + id);
        if (!factions_.try_emplace(id).second)
            throw std::invalid_argument("duplicate faction: " + id);
    }

    if (auto error = index_rules(factions_, rules_); !error.empty())
        throw std::invalid_argument(error);
}

FactionRelations::Index FactionRelations::empty_index() const {
    Index index;
    for (const auto& entry : factions_) index.try_emplace(entry.first);
    return index;
}

std::string FactionRelations::index_rules(Index& index, const std::vector<RelationRule>& rules) {
    for (const auto& [source, target, relation, direction] : rules) {
        const auto from = index.find(source);
        const auto to = index.find(target);
        if (from == index.end() || to == index.end() || source == target)
            return "invalid faction pair: " + source + " -> " + target;
        if (relation != Relation::neutral && relation != Relation::friendly && relation != Relation::hostile)
            return "invalid faction relation: " + source + " -> " + target;
        if (direction != Direction::one_way && direction != Direction::both)
            return "invalid faction direction: " + source + " -> " + target;
        // 双向规则拆为两个方向，和单向规则使用相同的冲突检查。
        if (!from->second.emplace(target, relation).second)
            return "duplicate faction relation: " + source + " -> " + target;
        if (direction == Direction::both && !to->second.emplace(source, relation).second)
            return "duplicate faction relation: " + target + " -> " + source;
    }
    return {};
}

bool FactionRelations::validate_config(const std::vector<RelationRule>& rules) const {
    auto index = empty_index();
    return index_rules(index, rules).empty();
}

bool FactionRelations::apply_config(std::vector<RelationRule> rules) {
    auto index = empty_index();
    if (!index_rules(index, rules).empty()) return false;
    factions_.swap(index);
    rules_.swap(rules);
    return true;
}

bool FactionRelations::contains(std::string_view id) const noexcept {
    return factions_.contains(id);
}

Relation FactionRelations::relation(std::string_view source, std::string_view target) const noexcept {
    const auto from = factions_.find(source);
    if (from == factions_.end()) return Relation::neutral;
    if (source == target) return Relation::friendly;
    // 建表时已校验所有目标，未登记的目标不会命中索引。
    const auto to = from->second.find(target);
    return to == from->second.end() ? Relation::neutral : to->second;
}

} // namespace gamekit::faction
