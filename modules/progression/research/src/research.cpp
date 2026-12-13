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

    std::vector<std::size_t> references(count);
    for (const auto& tech : technologies) {
        std::set<TechnologyId> seen;
        for (const auto id : tech.prerequisites) {
            const auto it = indices_.find(id);
            if (it == indices_.end() || !seen.insert(id).second)
                throw std::invalid_argument("unknown or duplicate prerequisite");
            ++references[it->second];
        }
    }

    // 从无人依赖的科技向前置逐层移除，剩余节点说明存在依赖环。
    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i < count; ++i)
        if (references[i] == 0) ready.push_back(i);
    for (std::size_t i = 0; i < ready.size(); ++i) {
        for (const auto id : technologies[ready[i]].prerequisites) {
            const auto index = indices_.at(id);
            if (--references[index] == 0) ready.push_back(index);
        }
    }
    if (ready.size() != count) throw std::invalid_argument("cyclic research prerequisites");
    state_.technologies = std::move(technologies);
    state_.points.resize(count);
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
