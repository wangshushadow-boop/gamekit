#pragma once

#include <cstdint>
#include <string>

namespace gamekit::economy {
// 每个币种由宿主指定标识，金额始终使用该币种的整数最小单位。
using CurrencyId = std::string;
using Amount = std::uint64_t;
}
