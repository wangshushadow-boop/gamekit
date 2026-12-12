#pragma once
#include "game_generated.h"
#include <cmath>
#include <span>
#include <string_view>

namespace nautilus::net {
constexpr uint16_t version = 4;
constexpr size_t max_packet = 1024 * 1024;
inline void finish(flatbuffers::FlatBufferBuilder& b, Payload kind, flatbuffers::Offset<void> body) {
    FinishPacketBuffer(b, CreatePacket(b, version, kind, body));
}
inline const Packet* read(std::span<const uint8_t> bytes) {
    if(bytes.empty() || bytes.size()>max_packet) return nullptr;
    flatbuffers::Verifier verifier(bytes.data(),bytes.size());
    if(!VerifyPacketBuffer(verifier)) return nullptr;
    const auto* packet=GetPacket(bytes.data());
    return packet->version()==version ? packet : nullptr;
}
inline Operation operation(std::string_view name) {
    for(auto op:EnumValuesOperation()) if(name==EnumNameOperation(op)) return op;
    return Operation::Invalid;
}
}
