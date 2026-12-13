#include "gamekit/economy/ledger.hpp"
#include <algorithm>
#include <type_traits>

namespace gamekit::economy {
const Record* Ledger::find(RequestId id) const noexcept {
    const auto it = requests_.find(id);
    return it == requests_.end() ? nullptr : &records_[it->second];
}

Error Ledger::append(const Record& record, const Delivery& deliver) {
    // 在交付前完成所有可能分配内存的操作，回调只能看到已提交的流水。
    if (records_.size() == records_.capacity()) {
        const auto size = records_.size();
        if (size == records_.max_size()) return ECONOMY_OVERFLOW;
        records_.reserve(size + std::min(size ? size : std::size_t{16}, records_.max_size() - size));
    }
    const auto [it, inserted] = requests_.emplace(record.request_id, records_.size());
    if (!inserted) return ECONOMY_REQUEST_CONFLICT;
    if (deliver) {
        delivering_ = true;
        try {
            const bool accepted = deliver(record);
            delivering_ = false;
            if (!accepted) {
                requests_.erase(it);
                return ECONOMY_DELIVERY_REJECTED;
            }
        } catch (...) {
            delivering_ = false;
            requests_.erase(it);
            throw;
        }
    }
    static_assert(std::is_nothrow_copy_constructible_v<Record>);
    records_.push_back(record);
    return ECONOMY_OK;
}

Error Ledger::read(std::uint64_t offset, std::span<Record> out, std::uint32_t& written) const noexcept {
    if (offset > size() || out.size() > UINT32_MAX) return ECONOMY_INVALID_ARGUMENT;
    const auto start = static_cast<std::size_t>(offset);
    const auto count = std::min(out.size(), records_.size() - start);
    if (count) std::copy_n(records_.data() + start, count, out.data());
    written = static_cast<std::uint32_t>(count);
    return ECONOMY_OK;
}
}
