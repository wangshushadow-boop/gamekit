#pragma once

#include "currency.hpp"
#include "types.hpp"

namespace gamekit::economy {
struct Wallet {
    CurrencyId currency_id;
    Amount balance_minor = 0;
};
}
