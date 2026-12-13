#include "gamekit/social/social.hpp"

#include <algorithm>

namespace gamekit::social {

bool SocialGraph::request_friendship(PlayerId sender, PlayerId recipient) {
    if (!sender || !recipient || sender == recipient || has_request(recipient, sender) ||
        are_friends(sender, recipient) || has_blocked(sender, recipient) || has_blocked(recipient, sender))
        return false;
    return requests_.emplace(sender, recipient).second;
}

bool SocialGraph::accept_request(PlayerId recipient, PlayerId sender) {
    const auto it = requests_.find({sender, recipient});
    if (it == requests_.end()) return false;
    friendships_.insert(std::minmax(sender, recipient));
    requests_.erase(it);
    return true;
}

bool SocialGraph::reject_request(PlayerId recipient, PlayerId sender) noexcept {
    return requests_.erase({sender, recipient}) != 0;
}

bool SocialGraph::remove_friend(PlayerId player, PlayerId other) noexcept {
    return friendships_.erase(std::minmax(player, other)) != 0;
}

bool SocialGraph::block(PlayerId player, PlayerId other) {
    if (!player || !other || player == other || !blocks_.emplace(player, other).second)
        return false;
    // 屏蔽终止双方的好友关系和申请，对方的屏蔽仍由对方控制。
    requests_.erase({player, other});
    requests_.erase({other, player});
    friendships_.erase(std::minmax(player, other));
    return true;
}

bool SocialGraph::unblock(PlayerId player, PlayerId other) noexcept {
    return blocks_.erase({player, other}) != 0;
}

bool SocialGraph::has_request(PlayerId sender, PlayerId recipient) const noexcept {
    return requests_.contains({sender, recipient});
}

bool SocialGraph::are_friends(PlayerId player, PlayerId other) const noexcept {
    return friendships_.contains(std::minmax(player, other));
}

bool SocialGraph::has_blocked(PlayerId player, PlayerId other) const noexcept {
    return blocks_.contains({player, other});
}

SocialSnapshot SocialGraph::capture() const {
    return {{requests_.begin(), requests_.end()},
            {friendships_.begin(), friendships_.end()},
            {blocks_.begin(), blocks_.end()}};
}

bool SocialGraph::restore(const SocialSnapshot& snapshot) {
    SocialGraph candidate;
    // 先装入屏蔽，避免后续屏蔽操作清掉冲突记录而掩盖非法快照。
    for (const auto& [player, other] : snapshot.blocks)
        if (!candidate.block(player, other)) return false;
    for (const auto& [sender, recipient] : snapshot.requests)
        if (!candidate.request_friendship(sender, recipient)) return false;
    for (const auto& [first, second] : snapshot.friendships) {
        if (first >= second || !candidate.request_friendship(first, second) ||
            !candidate.accept_request(second, first)) return false;
    }
    *this = std::move(candidate);
    return true;
}

} // namespace gamekit::social
