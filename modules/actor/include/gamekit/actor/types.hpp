#pragma once
#include <cstdint>

namespace gamekit::actor {
using ActorId=uint64_t;
enum class ControllerKind:uint8_t {none,ai,player};
}
