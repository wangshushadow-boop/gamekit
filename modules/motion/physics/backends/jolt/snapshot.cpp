#include "jolt_world.hpp"
#include <Jolt/Physics/StateRecorderImpl.h>
#include <string>
#include <stdexcept>

namespace gamekit::physics::jolt {
namespace {
struct Saved final : Snapshot {
    std::uint64_t owner, revision, last_step_revision;
    std::string state;
};
}

std::unique_ptr<const Snapshot> JoltWorld::capture() const {
    auto saved = std::make_unique<Saved>();
    saved->owner = identity();
    saved->revision = revision_;
    saved->last_step_revision = last_step_revision_;
    JPH::StateRecorderImpl stream;
    system_.SaveState(stream);
    // 刚体快照不含角色上方向和支撑信息。按稳定槽位顺序单独记录。
    for (const auto& [slot, actor] : characters_) {
        stream.Write(actor->GetUp());
        actor->SaveState(stream);
    }
    if (stream.IsFailed()) throw std::runtime_error("physics capture failed");
    saved->state = stream.GetData();
    return saved;
}

bool JoltWorld::restore(const Snapshot& snapshot) {
    const auto* saved = dynamic_cast<const Saved*>(&snapshot);
    if (!saved || saved->owner != identity() || saved->revision != revision_) return false;

    const auto apply = [&](const Saved& data) {
        JPH::StateRecorderImpl stream;
        stream.WriteBytes(data.state.data(), data.state.size());
        stream.Rewind();
        if (!system_.RestoreState(stream)) return false;
        for (auto& [slot, actor] : characters_) {
            JPH::Vec3 up;
            stream.Read(up);
            if (stream.IsFailed()) return false;
            actor->SetUp(up);
            actor->RestoreState(stream);
            if (stream.IsFailed()) return false;
        }
        last_step_revision_ = data.last_step_revision;
        return !stream.IsFailed();
    };
    const auto before = capture();
    const auto rollback = [&] {
        if (!apply(static_cast<const Saved&>(*before))) throw std::runtime_error("physics rollback failed");
    };
    try {
        if (apply(*saved)) return true;
    } catch (...) {
        rollback();
        throw;
    }
    rollback();
    return false;
}
}
