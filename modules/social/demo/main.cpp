#include "gamekit/social/social.hpp"

#include <iostream>

int main() {
    using namespace gamekit::social;
    SocialGraph graph;
    if (!graph.request_friendship(7, 12) || graph.request_friendship(7, 12)) return 1;
    if (!graph.accept_request(12, 7) || !graph.are_friends(7, 12)) return 1;
    std::cout << "Players 7 and 12 are friends.\n";
    if (!graph.remove_friend(7, 12) || graph.are_friends(12, 7)) return 1;
    if (!graph.block(12, 7) || graph.request_friendship(7, 12)) return 1;
    std::cout << "Player 12 blocked player 7. New request denied.\n";
    return graph.unblock(12, 7) && graph.request_friendship(7, 12) ? 0 : 1;
}
