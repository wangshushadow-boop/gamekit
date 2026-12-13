#include "gamekit/status_effect/template_loader.hpp"
#include <fstream>
#include <stdexcept>

int main(int argc, char** argv) {
    using namespace gamekit::status_effect;
    if (argc != 3) return 1;
    const auto d = load_template(argv[1]);
    if (d.id != 1 || d.policy != StackPolicy::stack || d.max_stacks != 3 ||
        d.duration_s != 3 || d.period_s != 1 || d.tags != 4) return 2;
    for (const char* fields : {"id: 2", "max_stacks: 0", "other: 1, max_stacks: 1",
                              "max_stacks: 1, max_stacks: 1", "max_stacks: 1, tags: 2"}) {
        std::ofstream out(argv[2]);
        out << "schema_version: 1\neffect: {id: 1, duration_s: 1, period_s: 0, tags: 0, policy: refresh, "
            << fields << "}\n";
        out.close();
        if (!out) return 3;
        try { load_template(argv[2]); return 4; }
        catch (const std::runtime_error&) {}
    }
}
