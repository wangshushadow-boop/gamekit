#include "gamekit/faction/faction.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace gamekit::faction {
namespace {

using Pair = std::pair<std::string_view, std::string_view>;

Pair key(const RelationOverride& row) noexcept {
    return {row.source, row.target};
}

bool valid_relation(Relation relation) noexcept {
    return relation == Relation::neutral || relation == Relation::friendly || relation == Relation::hostile;
}

Relation lookup(const auto& targets, std::string_view target) noexcept {
    const auto it = targets.find(target);
    return it == targets.end() ? Relation::neutral : it->second;
}

const RelationOverride* find_override(const std::vector<RelationOverride>& rows, Pair pair) noexcept {
    const auto it = std::ranges::lower_bound(rows, pair, {}, key);
    return it != rows.end() && key(*it) == pair ? &*it : nullptr;
}

} // namespace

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
        if (!valid_relation(relation))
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

bool FactionRelations::apply_config(std::vector<RelationRule> rules, std::vector<RelationChange>* changes) {
    auto index = empty_index();
    if (!index_rules(index, rules).empty()) return false;
    if (changes) {
        std::vector<RelationChange> pending;
        // 只比较新旧底表中显式声明过的方向，临时覆盖仍然优先。
        for (const auto& [source, before] : factions_) {
            const auto& after = index.at(source);
            const auto record = [&](const std::string& target, Relation old_value, Relation new_value) {
                if (old_value != new_value && !find_override(overrides_, {source, target}))
                    pending.push_back({source, target, old_value, new_value, now_});
            };
            for (const auto& [target, value] : before)
                record(target, value, lookup(after, target));
            for (const auto& [target, value] : after)
                if (!before.contains(target)) record(target, Relation::neutral, value);
        }
        changes->swap(pending);
    }
    factions_.swap(index);
    rules_.swap(rules);
    return true;
}

bool FactionRelations::set_override(const RelationRule& rule, Tick expires_at,
                                    std::vector<RelationChange>* changes) {
    const auto& [source, target, value, direction] = rule;
    if (expires_at <= now_ || source == target || !contains(source) || !contains(target) ||
        !valid_relation(value) || (direction != Direction::one_way && direction != Direction::both))
        return false;

    // 双向覆盖在副本中一次提交，单向改写只替换对应方向及其期限。
    auto next = overrides_;
    std::vector<RelationChange> pending;
    const auto assign = [&](const std::string& from, const std::string& to) {
        const Pair pair{from, to};
        const auto it = std::ranges::lower_bound(next, pair, {}, key);
        if (it != next.end() && key(*it) == pair)
            *it = {from, to, value, expires_at};
        else
            next.insert(it, {from, to, value, expires_at});
        if (changes) {
            const auto before = relation(from, to);
            if (before != value) pending.push_back({from, to, before, value, now_});
        }
    };
    assign(source, target);
    if (direction == Direction::both) assign(target, source);
    overrides_.swap(next);
    if (changes) changes->swap(pending);
    return true;
}

bool FactionRelations::advance(Tick now, std::vector<RelationChange>* changes) {
    if (now < now_) return false;
    const auto expired = [now](const RelationOverride& row) { return row.expires_at <= now; };
    if (changes) {
        std::vector<RelationChange> pending;
        for (const auto& row : overrides_) {
            if (!expired(row)) continue;
            // 到期时读取最新底表，跨过多个期限仍按实际到期刻度通知。
            const auto after = lookup(factions_.at(row.source), row.target);
            if (after != row.relation)
                pending.push_back({row.source, row.target, row.relation, after, row.expires_at});
        }
        std::ranges::stable_sort(pending, {}, &RelationChange::tick);
        changes->swap(pending);
    }
    std::erase_if(overrides_, expired);
    now_ = now;
    return true;
}

std::vector<std::string> FactionRelations::faction_ids() const {
    std::vector<std::string> ids;
    ids.reserve(factions_.size());
    for (const auto& entry : factions_) ids.push_back(entry.first);
    return ids;
}

FactionSnapshot FactionRelations::capture() const {
    return {faction_ids(), rules_, now_, overrides_};
}

bool FactionRelations::restore(FactionSnapshot snapshot) {
    if (snapshot.rules != rules_ || snapshot.factions != faction_ids()) return false;
    auto& rows = snapshot.overrides;
    std::ranges::sort(rows, {}, key);
    if (std::ranges::adjacent_find(rows, {}, key) != rows.end()) return false;
    for (const auto& row : rows) {
        if (row.expires_at <= snapshot.now || row.source == row.target ||
            !contains(row.source) || !contains(row.target) || !valid_relation(row.relation))
            return false;
    }
    overrides_.swap(rows);
    now_ = snapshot.now;
    return true;
}

bool FactionRelations::contains(std::string_view id) const noexcept {
    return factions_.contains(id);
}

Relation FactionRelations::relation(std::string_view source, std::string_view target) const noexcept {
    const auto from = factions_.find(source);
    if (from == factions_.end()) return Relation::neutral;
    if (source == target) return Relation::friendly;
    // 底表和临时覆盖都只包含已登记的目标。
    if (auto row = find_override(overrides_, {source, target})) return row->relation;
    return lookup(from->second, target);
}

} // namespace gamekit::faction
