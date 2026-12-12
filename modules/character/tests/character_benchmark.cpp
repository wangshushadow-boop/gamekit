#include "gamekit/character/character_manager.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>

using namespace gamekit::character;
using Clock = std::chrono::steady_clock;
using Samples = std::vector<double>;
template<class F> double measure(F&& action) {
    const auto start = Clock::now();
    action();
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}
void report(const char* label, Samples samples) {
    std::sort(samples.begin(), samples.end());
    auto percentile = [&](unsigned p) {
        return samples[(samples.size() * p + 99) / 100 - 1];
    };
    std::cout << label << " p50=" << percentile(50) << " p95=" << percentile(95)
              << " p99=" << percentile(99) << " ms\n";
}
int main() {
    // 不含 YAML 解析、渲染、战斗或 AI；每次采样新建管理器。
    for (std::size_t count : {100, 1000, 10000}) {
        std::vector<CharacterId> ids(count);
        std::iota(ids.begin(),ids.end(),CharacterId{1});
        std::array<Samples, 4> samples;
        double checksum = 0;
        for (int repeat = 0; repeat < 30; ++repeat) {
            CharacterManager manager;
            CharacterDefinition definition;
            definition.id = "bench";
            definition.name = "测试角色";
            definition.attributes={{"capacity",100}};
            definition.resources={{"health",{"capacity",true}}};
            if (manager.register_template(definition) != CharacterError::none) return 1;
            samples[0].push_back(measure([&] {
                if(manager.create_batch(ids,"bench")!=CharacterError::none)std::exit(1);
            }));
            samples[1].push_back(measure([&] {
                auto snapshots = manager.get_snapshots(ids);
                for (const auto& s : snapshots) {
                    if (!s) std::exit(1);
                    checksum += s.value.resources.at("health");
                }
            }));
            samples[2].push_back(measure([&] {
                for (auto id : ids)
                    if (!manager.apply_resource_delta(id,"health", -1)) std::exit(1);
            }));
            samples[3].push_back(measure([&] {
                for (auto id : ids)
                    if (manager.destroy(id) != CharacterError::none) std::exit(1);
            }));
        }
        std::cout << "角色数=" << count << " 样本=30 checksum=" << checksum << '\n';
        report("create_batch", samples[0]); report("get_snapshots", samples[1]);
        report("health_update", samples[2]); report("destroy", samples[3]);
    }
}
