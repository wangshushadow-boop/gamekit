#pragma once

#include "transaction.hpp"
#include <cstddef>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace gamekit::economy {
class Ledger {
public:
    std::uint64_t size() const noexcept { return records_.size(); }
    Error read(std::uint64_t offset, std::span<Record> out, std::uint32_t& written) const noexcept;

private:
    friend class EconomyManager;
    struct Entry {
        std::size_t index;
        std::uint64_t remaining;
        std::string context;
    };
    const Entry* find(RequestId id) const noexcept;
    std::uint64_t* frozen_source(const Record& record) noexcept;
    Error append(const Record& record, const Delivery& deliver, std::string_view context);

    std::vector<Record> records_;
    std::unordered_map<RequestId, Entry> requests_;
    bool delivering_ = false;
};
}
