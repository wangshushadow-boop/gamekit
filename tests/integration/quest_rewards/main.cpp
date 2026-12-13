#include "gamekit/loot/loot.hpp"
#include "gamekit/objective/objective.hpp"
#include "gamekit/quest/quest.hpp"
#include "gamekit/reservation/reservation.hpp"
#include <iostream>
#include <optional>
#include <span>

using namespace gamekit;

int main() {
    // 一名玩家接取采样任务。工作台只有一个名额，可在过期后重新预约。
    quest::Quest assignment;
    objective::Counter samples(2);
    reservation::ReservationPool station(42, 1);
    constexpr reservation::HolderId player = 7;
    constexpr reservation::Tick now = 2;
    const auto attempt = assignment.accept(0);
    const auto expired = station.acquire(player, 2);
    if (!attempt || !expired || station.acquire(8, 1)) return 1;

    loot::Table table;
    table.guaranteed = {{1, 2, 2}};
    table.groups = {{{{2}, 3}, {{3}, 1}}};
    const double draws[] = {0.75};
    const auto submit = [&](const reservation::Token& ticket, std::span<const double> random)
        -> std::optional<loot::Drops> {
        if (ticket.holder != player || !station.valid(ticket)) return std::nullopt;

        // 在副本中检查本轮任务，抽取失败可用原凭证重试。
        auto completed = assignment;
        if (!completed.complete(*attempt, samples.complete(), now)) return std::nullopt;
        auto reward = loot::roll(table, random);
        if (!reward || !station.release(ticket)) return std::nullopt;
        assignment = completed;
        return reward;
    };

    samples.add();
    if (!station.advance(now) || station.valid(*expired)) return 1;
    const auto other = station.acquire(8, 1);
    if (!other || submit(*other, draws) || !station.release(*other)) return 1;
    const auto current = station.acquire(player, 5);
    if (!current || submit(*current, draws)) return 1;
    samples.add();
    if (submit(*expired, draws) || submit(*current, {}) || !station.valid(*current)) return 1;
    const auto reward = submit(*current, draws);
    if (!reward || *reward != loot::Drops{{1, 2}, {3, 1}} || station.available() != 1) return 1;

    // 换用有效的新凭证仍不能重复完成同一轮。
    const auto retry = station.acquire(player, 5);
    if (!retry || submit(*retry, draws) || assignment.completions() != 1) return 1;
    if (!station.release(*retry)) return 1;
    std::cout << "completed=" << assignment.completions() << " reward_types=" << reward->size() << '\n';
}
