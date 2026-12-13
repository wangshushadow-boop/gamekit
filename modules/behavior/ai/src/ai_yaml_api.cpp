#include "gamekit/ai/template_loader.hpp"
#include <unordered_map>
#include <utility>

struct ai_context {
    std::unordered_map<std::string, gamekit::ai::Definition> templates;
};

namespace {
ai_error lookup(const ai_context* context, const char* id, const gamekit::ai::Definition*& out) noexcept {
    if (!context || !id) return AI_INVALID_ARGUMENT;
    try {
        const auto it = context->templates.find(id);
        if (it == context->templates.end()) return AI_UNKNOWN_TEMPLATE;
        out = &it->second;
        return AI_OK;
    } catch (...) {
        return AI_INTERNAL_ERROR;
    }
}
}

extern "C" {
ai_context* ai_create_context(void) {
    try {
        return new ai_context;
    } catch (...) {
        return nullptr;
    }
}

void ai_destroy_context(ai_context* context) { delete context; }

ai_error ai_load_template(ai_context* context, const char* path) {
    if (!context || !path || !*path) return AI_INVALID_ARGUMENT;
    try {
        auto result = gamekit::ai::load_template(std::filesystem::u8path(path));
        if (!result) return result.error;
        auto& definition = result.value;
        auto id = std::move(definition.id);
        if (!context->templates.try_emplace(std::move(id), std::move(definition)).second)
            return AI_DUPLICATE_TEMPLATE;
        return AI_OK;
    } catch (...) {
        return AI_INTERNAL_ERROR;
    }
}

ai_error ai_get_rule(const ai_context* context, const char* id, ai_rule* out) {
    if (!out) return AI_INVALID_ARGUMENT;
    const gamekit::ai::Definition* definition = nullptr;
    if (auto error = lookup(context, id, definition)) return error;
    *out = definition->rule;
    return AI_OK;
}

ai_error ai_get_behaviors(const ai_context* context, const char* id, const ai_behavior** data, uint32_t* count) {
    if (!data || !count) return AI_INVALID_ARGUMENT;
    const gamekit::ai::Definition* definition = nullptr;
    if (auto error = lookup(context, id, definition)) return error;
    *data = definition->behaviors.data();
    *count = static_cast<uint32_t>(definition->behaviors.size());
    return AI_OK;
}

ai_error ai_get_schedule(const ai_context* context, const char* id, uint64_t* period_ticks,
                         const ai_schedule_window** windows, uint32_t* count) {
    if (!period_ticks || !windows || !count) return AI_INVALID_ARGUMENT;
    const gamekit::ai::Definition* definition = nullptr;
    if (auto error = lookup(context, id, definition)) return error;
    *period_ticks = definition->schedule.period_ticks;
    *windows = definition->schedule.windows.data();
    *count = static_cast<uint32_t>(definition->schedule.windows.size());
    return AI_OK;
}
}
