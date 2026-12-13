#include "gamekit/ai/decision.hpp"
#ifdef GAMEKIT_AI_YAML
#include "gamekit/ai/template_loader.hpp"
#endif
#include <iostream>

using namespace gamekit::ai;

static int run_demo(const Rule& rule, std::span<const Behavior> behaviors) {
    const Candidate candidates[] = {{1, 2, 0, 0, 0, 15, 0}, {2, 6, 30, 0, 0, 15, 0}};
    Intent intent{};
    if (decide(rule, {0, 2, 1, 3}, candidates, behaviors, intent) != AI_OK) return 1;
    std::cout << "target=" << intent.target_id << " action=" << intent.action << " score=" << intent.score << '\n';
    return 0;
}

int main(int argc, char** argv) {
#ifdef GAMEKIT_AI_YAML
    if (argc == 2) {
        std::string diagnostic;
        const auto loaded = load_template(argv[1], &diagnostic);
        if (!loaded) {
            std::cerr << diagnostic << '\n';
            return 1;
        }
        return run_demo(loaded.value.rule, loaded.value.behaviors);
    }
#else
    (void)argv;
#endif
    if (argc != 1) return 1;
    constexpr Rule rule{15, 90, 1, .5f, 1, 15, 0, AI_WEIGHTED};
    constexpr Behavior behaviors[] = {{101, 1, 0, AI_TARGET_NEAR, 5}, {310, 0, 0, AI_TARGET_FAR, 1}};
    return run_demo(rule, behaviors);
}
