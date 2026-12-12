#include "jolt_world.hpp"
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>

namespace gamekit::physics::jolt {
namespace {
struct Runtime {
    // 已初始化的宿主保留注册表的所有权，多个世界只共享这份运行时。
    const bool owner = JPH::Factory::sInstance == nullptr;
    Runtime() {
        if (!owner) return;
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory;
        JPH::RegisterTypes();
    }
    ~Runtime() {
        if (!owner) return;
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
};
}

void initialize_runtime() {
    static Runtime runtime;
}
}
