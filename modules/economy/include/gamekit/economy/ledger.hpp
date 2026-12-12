#pragma once

#include "transaction.hpp"
#include <cstddef>
#include <span>
#include <unordered_map>
#include <vector>

namespace gamekit::economy {
class Ledger {
public:
    std::uint64_t size() const noexcept { return records_.size(); }
    Error read(std::uint64_t offset, std::span<Record> out, std::uint32_t& written) const noexcept;

private:
    friend class EconomyManager;
    const Record* find(RequestId id) const noexcept;
    Error append(const Record& record, const Delivery& deliver);

    std::vector<Record> records_;
    std::unordered_map<RequestId, std::size_t> requests_;
    bool delivering_ = false;
};
}
