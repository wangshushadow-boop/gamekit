#include "gamekit/social/social.hpp"

#include <iostream>
#include <limits>

using namespace gamekit::social;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << " " << #expr << '\n'; return 1; } } while (false)

int main() {
    SocialGraph graph;
    CHECK(!graph.request_friendship(0, 1) && !graph.request_friendship(2, 0));
    CHECK(!graph.block(0, 1) && !graph.block(1, 0));
    CHECK(!graph.request_friendship(1, 1) && !graph.block(1, 1));
    CHECK(!graph.accept_request(1, 1) && !graph.reject_request(1, 1));
    CHECK(!graph.unblock(1, 1) && !graph.remove_friend(1, 1));
    CHECK(graph.capture() == SocialSnapshot{});

    CHECK(graph.request_friendship(2, 1));
    CHECK(graph.has_request(2, 1) && !graph.has_request(1, 2));
    const auto pending = graph.capture();
    CHECK(!graph.request_friendship(2, 1) && !graph.request_friendship(1, 2));
    CHECK(!graph.accept_request(2, 1) && !graph.reject_request(2, 1));
    CHECK(!graph.remove_friend(1, 2) && !graph.accept_request(3, 2));
    CHECK(graph.capture() == pending);
    CHECK(graph.reject_request(1, 2) && !graph.accept_request(1, 2));
    CHECK(graph.request_friendship(2, 1) && graph.accept_request(1, 2));
    CHECK(graph.are_friends(1, 2) && graph.are_friends(2, 1));
    CHECK(!graph.has_request(2, 1) && !graph.accept_request(1, 2));
    CHECK(!graph.request_friendship(1, 2) && !graph.request_friendship(2, 1));
    CHECK(graph.remove_friend(2, 1) && !graph.remove_friend(1, 2));
    CHECK(!graph.are_friends(1, 2) && !graph.are_friends(2, 1));

    CHECK(graph.request_friendship(1, 2) && graph.block(2, 1));
    CHECK(!graph.has_request(1, 2) && !graph.accept_request(2, 1));
    CHECK(graph.has_blocked(2, 1) && !graph.has_blocked(1, 2));
    CHECK(!graph.block(2, 1) && !graph.unblock(1, 2));
    CHECK(!graph.request_friendship(1, 2) && !graph.request_friendship(2, 1));
    CHECK(graph.block(1, 2) && graph.unblock(2, 1));
    CHECK(!graph.request_friendship(2, 1) && graph.unblock(1, 2));
    CHECK(graph.capture() == SocialSnapshot{});
    CHECK(graph.request_friendship(1, 2) && graph.accept_request(2, 1));
    CHECK(graph.block(2, 1) && !graph.are_friends(1, 2));
    CHECK(graph.unblock(2, 1) && !graph.are_friends(2, 1));

    constexpr auto max_id = std::numeric_limits<PlayerId>::max();
    CHECK(graph.request_friendship(max_id, 1) && graph.accept_request(1, max_id));
    CHECK(graph.request_friendship(3, 1) && graph.block(1, 2) && graph.block(2, 1));
    const SocialSnapshot saved{{{3, 1}}, {{1, max_id}}, {{1, 2}, {2, 1}}};
    CHECK(graph.capture() == saved);
    SocialGraph other;
    CHECK(other.restore(saved) && other.capture() == saved);
    CHECK(other.accept_request(1, 3) && other.remove_friend(max_id, 1));
    CHECK(other.unblock(1, 2) && other.has_blocked(2, 1));
    CHECK(graph.capture() == saved);

    const auto rejects = [&](const SocialSnapshot& invalid) {
        return !graph.restore(invalid) && graph.capture() == saved;
    };
    CHECK(rejects({{{1, 0}}, {}, {}}));
    CHECK(rejects({{}, {{0, 2}}, {}}));
    CHECK(rejects({{}, {}, {{0, 1}}}));
    CHECK(rejects({{{1, 1}}, {}, {}}));
    CHECK(rejects({{}, {{2, 2}}, {}}));
    CHECK(rejects({{}, {}, {{3, 3}}}));
    CHECK(rejects({{{1, 2}, {1, 2}}, {}, {}}));
    CHECK(rejects({{{1, 2}, {2, 1}}, {}, {}}));
    CHECK(rejects({{}, {{2, 1}}, {}}));
    CHECK(rejects({{}, {{1, 2}, {1, 2}}, {}}));
    CHECK(rejects({{}, {}, {{2, 1}, {2, 1}}}));
    CHECK(rejects({{{2, 1}}, {{1, 2}}, {}}));
    CHECK(rejects({{{2, 1}}, {}, {{1, 2}}}));
    CHECK(rejects({{}, {{1, 2}}, {{2, 1}}}));
    CHECK(graph.restore({}) && graph.capture() == SocialSnapshot{});
}
