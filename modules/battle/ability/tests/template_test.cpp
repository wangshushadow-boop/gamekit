#include "gamekit/ability/template_loader.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    using namespace gamekit::ability;
    const AbilityDefinition expected{"blink", {{"mana", 10}}, 1, 2, 0.5, 7, 1, 2, 3};
    if (load_template(argv[1]) != expected) return 1;
    std::ifstream input(argv[1]);
    const std::string yaml{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    auto rejects = [&](const std::string& key, const std::string& replacement) {
        auto invalid = yaml;
        invalid.replace(invalid.find(key), key.size(), replacement);
        std::ofstream out(argv[2]);
        out << invalid;
        out.close();
        if (!out) throw std::runtime_error("无法写入临时配置");
        try { (void)load_template(argv[2]); }
        catch (const std::exception&) { return true; }
        return false;
    };
    return rejects("schema_version: 1", "schema_version: 0") &&
           rejects("id: blink", "id: blink\n  id: blink") &&
           rejects("amount: 10", "amount: -1") &&
           rejects("blocked_tags: 2", "blocked_tags: 1") &&
           rejects("recharge_s: 3", "recharge_s: 0") &&
           rejects("cooldown_s: 0.5", "unknown: 1") ? 0 : 1;
}
