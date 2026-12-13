#pragma once

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace gamekit::social {

using PlayerId = std::uint64_t;
using PlayerPair = std::pair<PlayerId, PlayerId>;

struct SocialSnapshot {
    std::vector<PlayerPair> requests;
    std::vector<PlayerPair> friendships; // 好友按编号从小到大记录一次。
    std::vector<PlayerPair> blocks;
    bool operator==(const SocialSnapshot&) const = default;
};

class SocialGraph {
public:
    [[nodiscard]] bool request_friendship(PlayerId sender, PlayerId recipient);
    [[nodiscard]] bool accept_request(PlayerId recipient, PlayerId sender);
    [[nodiscard]] bool reject_request(PlayerId recipient, PlayerId sender) noexcept;
    [[nodiscard]] bool remove_friend(PlayerId player, PlayerId other) noexcept;
    [[nodiscard]] bool block(PlayerId player, PlayerId other);
    [[nodiscard]] bool unblock(PlayerId player, PlayerId other) noexcept;

    [[nodiscard]] bool has_request(PlayerId sender, PlayerId recipient) const noexcept;
    [[nodiscard]] bool are_friends(PlayerId player, PlayerId other) const noexcept;
    [[nodiscard]] bool has_blocked(PlayerId player, PlayerId other) const noexcept;

    [[nodiscard]] SocialSnapshot capture() const;
    [[nodiscard]] bool restore(const SocialSnapshot& snapshot);

private:
    std::set<PlayerPair> requests_;
    std::set<PlayerPair> friendships_;
    std::set<PlayerPair> blocks_;
};

} // namespace gamekit::social
