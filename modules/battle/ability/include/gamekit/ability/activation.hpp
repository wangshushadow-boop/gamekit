#pragma once

#include "definition.hpp"
#include <memory>
#include <span>

namespace gamekit::ability {
struct Resource {
    std::string_view id;
    double available;
};

struct ActivationContext {
    Tags tags = 0;
    std::span<const Resource> resources;
    SourceId source = 0; // 0 接受任意已授予来源
};

// 计划持有费用副本。只有生成它的集合可以提交，任意有效状态变更都会使计划失效。
class ActivationPlan {
public:
    explicit operator bool() const noexcept { return error_ == Error::none; }
    Error error() const noexcept { return error_; }
    std::string_view id() const noexcept { return id_; }
    std::span<const AbilityCost> costs() const noexcept { return costs_; }

private:
    friend class AbilitySet;
    Error error_ = Error::invalid_argument;
    struct Token {};
    std::shared_ptr<const Token> token_;
    std::string id_;
    std::vector<AbilityCost> costs_;
};
}
