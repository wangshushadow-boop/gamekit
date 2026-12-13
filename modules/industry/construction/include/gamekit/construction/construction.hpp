#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gamekit::construction {

using PartId = std::uint64_t;

struct Position {
    double x = 0, y = 0, z = 0;
    bool operator==(const Position&) const = default;
};

struct Socket {
    std::uint32_t kind = 0;
    Position offset;
    bool operator==(const Socket&) const = default;
};

struct Connection {
    PartId parent = 0;
    std::uint32_t socket = 0;
    std::uint32_t kind = 0;
    bool operator==(const Connection&) const = default;
};

struct Part {
    Position position;
    std::vector<Socket> sockets;
    std::optional<Connection> support;
    bool operator==(const Part&) const = default;
};

using StructureSnapshot = std::map<PartId, Part>;

class Structure {
public:
    [[nodiscard]] bool add_foundation(PartId id, Position position, std::vector<Socket> sockets);
    [[nodiscard]] std::optional<Position> snap(Connection target, Position proposed, double tolerance) const;
    [[nodiscard]] bool connect(PartId id, Connection target, Position proposed, double tolerance,
                               std::vector<Socket> sockets = {});
    [[nodiscard]] std::optional<Connection> support(PartId id) const;
    [[nodiscard]] bool remove(PartId id);

    [[nodiscard]] StructureSnapshot capture() const { return parts_; }
    [[nodiscard]] bool restore(StructureSnapshot snapshot);

private:
    StructureSnapshot parts_;
    std::map<std::pair<PartId, std::uint32_t>, PartId> children_;
};

} // namespace gamekit::construction
