#pragma once

#include <string>
#include <vector>

namespace gamekit::equipment {
struct SlotRule {
    std::string name;
    std::vector<std::string> categories;
};
using Layout = std::vector<SlotRule>;

bool valid_layout(const Layout& layout);
}
