#include "gamekit/combat/template_loader.hpp"
#include <filesystem>
#include <unordered_map>
#include <utility>

struct combat_context {
    std::unordered_map<std::string, combat_rule> rules;
};

extern "C" {
combat_context* combat_create_context(void) {
    try {
        return new combat_context;
    } catch (...) {
        return nullptr;
    }
}

void combat_destroy_context(combat_context* context) { delete context; }

combat_error combat_load_template(combat_context* context, const char* path) {
    if (!context || !path || !*path) return COMBAT_INVALID_ARGUMENT;
    try {
        auto result = gamekit::combat::load_template(std::filesystem::u8path(path));
        if (!result) return result.error;
        auto& definition = result.value;
        const bool inserted = context->rules.emplace(std::move(definition.id), definition.rule).second;
        if (!inserted) return COMBAT_DUPLICATE_TEMPLATE;
        return COMBAT_OK;
    } catch (...) {
        return COMBAT_INTERNAL_ERROR;
    }
}

combat_error combat_get_rule(const combat_context* context, const char* id, combat_rule* out) {
    if (!context || !id || !out) return COMBAT_INVALID_ARGUMENT;
    try {
        const auto it = context->rules.find(id);
        if (it == context->rules.end()) return COMBAT_UNKNOWN_TEMPLATE;
        *out = it->second;
        return COMBAT_OK;
    } catch (...) {
        return COMBAT_INTERNAL_ERROR;
    }
}
}
