#include "ground.hpp"
#include <RecastAlloc.h>
#include <cstdlib>
#include <iostream>

namespace {
std::size_t allocations = 0, releases = 0;

void* allocate(std::size_t size, rcAllocHint) {
    auto* block = std::malloc(size);
    if (block) ++allocations;
    return block;
}

void release(void* block) {
    if (block) ++releases;
    std::free(block);
}
}

int main() {
    using namespace gamekit::navigation;
    test::Ground floor;
    floor.rectangle(0, 0, 10, 10);
    auto world = make_world();
    // Recast 分配器是进程全局的，仅在独立测试里替换。烘焙后只保留 Detour 数据。
    rcAllocSetCustom(allocate, release);
    const auto result = world->rebuild(floor.geometry());
    rcAllocSetCustom(nullptr, nullptr);
    if (result != Error::none || !allocations || allocations != releases) {
        std::cerr << "Recast allocations=" << allocations << " releases=" << releases << '\n';
        return 1;
    }
}
