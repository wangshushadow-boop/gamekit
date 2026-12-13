#include "gamekit/growth/growth.hpp"
#include <iostream>

int main() {
    using namespace gamekit::growth;
    constexpr double starts[] = {4, 10};
    const Cycle crop(12, starts);
    double remaining_s = crop.duration_s();
    // 宿主给出普通、暂停、加速三个时段。
    constexpr Interval offline[] = {{4}, {60, 0}, {3, 2}};
    remaining_s = advance_segments(remaining_s, offline);
    const auto progress = crop.progress(remaining_s);
    std::cout << "stage=" << progress.stage << " progress=" << progress.fraction << '\n';
    if (progress.stage != 2 || progress.mature) return 1;

    remaining_s = advance(remaining_s, {2});
    const auto regrowth = crop.after_harvest(remaining_s, 1);
    if (!regrowth) return 1;
    // 示例假设宿主已发放果实，保留植株并从阶段 1 再生。
    remaining_s = *regrowth;
    std::cout << "regrowth_s=" << remaining_s << '\n';
    return remaining_s == 8 && !crop.after_harvest(remaining_s) ? 0 : 1;
}
