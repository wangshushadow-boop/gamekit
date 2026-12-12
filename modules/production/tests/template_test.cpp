#include "gamekit/production/template_loader.hpp"
#include <fstream>
#include <stdexcept>

int main(int argc, char** argv) {
    using namespace gamekit::production;
    if (argc != 3) return 1;
    const auto recipe = load_template(argv[1]);
    if (recipe.id != "woven_basket" || recipe.inputs.size() != 2 ||
        recipe.outputs.front().item != "basket" || recipe.duration_ms != 3000) return 2;
    for (const char* field : {"quantity: 0", "quantity: 1, quantity: 1", "count: 1", "quantity: 1, extra: 2"}) {
        std::ofstream out(argv[2]);
        out << "schema_version: 1\nrecipe:\n  id: weave\n  duration_ms: 10\n  inputs: [{item: reed, "
            << field << "}]\n  outputs: [{item: basket, quantity: 1}]\n";
        out.close();
        if (!out) return 3;
        try { load_template(argv[2]); return 4; }
        catch (const std::runtime_error&) {}
    }
}
