#include "gamekit/research/research.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace gamekit::research {

ResearchTree::ResearchTree(std::vector<Technology> technologies) {
    const auto count = technologies.size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto& tech = technologies[i];
        if (tech.id == 0 || tech.required == 0 || !indices_.emplace(tech.id, i).second)
            throw std::invalid_argument("invalid technology id or cost");
    }
    state_.technologies = std::move(technologies);
    if (!valid_prerequisites()) throw std::invalid_argument("invalid research prerequisites");
    state_.points.resize(count);
}

bool ResearchTree::valid_prerequisites(const Technology* replacement) const {
    // 仅在检查依赖图时替换候选节点，避免修改当前科技树。
    const auto prerequisites = [&](std::size_t index) -> const auto& {
        const auto& tech = state_.technologies[index];
        return replacement && tech.id == replacement->id ? replacement->prerequisites : tech.prerequisites;
    };
    const auto count = state_.technologies.size();
    std::vector<std::size_t> references(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::set<TechnologyId> seen;
        for (const auto id : prerequisites(i)) {
            const auto it = indices_.find(id);
            if (it == indices_.end() || !seen.insert(id).second) return false;
            ++references[it->second];
        }
    }

    // 从无人依赖的科技向前置逐层移除，剩余节点说明存在依赖环。
    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i < count; ++i)
        if (references[i] == 0) ready.push_back(i);
    for (std::size_t i = 0; i < ready.size(); ++i) {
        for (const auto id : prerequisites(ready[i])) {
            const auto index = indices_.at(id);
            if (--references[index] == 0) ready.push_back(index);
        }
    }
    return ready.size() == count;
}

std::optional<Technology> ResearchTree::config(TechnologyId id) const {
    const auto it = indices_.find(id);
    if (it == indices_.end()) return std::nullopt;
    return state_.technologies[it->second];
}

bool ResearchTree::validate_config(const Technology& technology) const {
    const auto it = indices_.find(technology.id);
    if (it == indices_.end() || technology.required == 0) return false;
    const auto& current = state_.technologies[it->second];
    const auto points = state_.points[it->second];
    // 已投入点数不变，调参不能触发或撤销解锁。
    if (technology.required < points) return false;
    if ((points == current.required) != (points == technology.required)) return false;
    if (technology.prerequisites == current.prerequisites) return true;
    return valid_prerequisites(&technology)
        && (points == 0 || prerequisites_met(technology, state_.points));
}

bool ResearchTree::apply_config(Technology technology) {
    if (!validate_config(technology)) return false;
    state_.technologies[indices_.at(technology.id)] = std::move(technology);
    return true;
}

bool ResearchTree::prerequisites_met(const Technology& technology,
                                     const std::vector<Points>& points) const noexcept {
    for (const auto id : technology.prerequisites) {
        const auto index = indices_.at(id);
        if (points[index] != state_.technologies[index].required) return false;
    }
    return true;
}

std::optional<Progress> ResearchTree::progress(TechnologyId id) const noexcept {
    const auto it = indices_.find(id);
    if (it == indices_.end()) return std::nullopt;
    const auto& tech = state_.technologies[it->second];
    const auto points = state_.points[it->second];
    return Progress{points, tech.required, points < tech.required && prerequisites_met(tech, state_.points)};
}

AdvanceResult ResearchTree::advance(TechnologyId id, Points amount) noexcept {
    const auto it = indices_.find(id);
    if (it == indices_.end() || amount == 0) return AdvanceResult::rejected;
    const auto& tech = state_.technologies[it->second];
    auto& points = state_.points[it->second];
    if (points == tech.required || !prerequisites_met(tech, state_.points)) return AdvanceResult::rejected;
    points += std::min(amount, tech.required - points);
    return points == tech.required ? AdvanceResult::unlocked : AdvanceResult::progressed;
}

bool ResearchTree::restore(const Snapshot& snapshot) {
    if (snapshot.technologies != state_.technologies || snapshot.points.size() != state_.points.size())
        return false;
    for (std::size_t i = 0; i < snapshot.points.size(); ++i) {
        const auto& tech = state_.technologies[i];
        const auto points = snapshot.points[i];
        if (points > tech.required || (points != 0 && !prerequisites_met(tech, snapshot.points)))
            return false;
    }
    state_.points = snapshot.points;
    return true;
}

} // namespace gamekit::research
