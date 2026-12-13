#pragma once

#include "currency.hpp"
#include "types.hpp"

namespace gamekit::economy {
struct Wallet {
    CurrencyId currency_id;
    Amount balance_minor = 0;
    Amount frozen_minor = 0;
    Amount available() const noexcept { return balance_minor - frozen_minor; }
};
}
