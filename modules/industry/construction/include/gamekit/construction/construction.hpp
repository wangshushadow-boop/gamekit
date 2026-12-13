#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gamekit::construction {

using PartId = std::uint64_t;

struct ConstructionConfig {
    double tolerance = 0; // 拟放置原点到吸附原点的最大距离，米
    bool operator==(const ConstructionConfig&) const = default;
};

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
    Position offset{}; // 子构件接头相对自身原点的偏移，米
    bool operator==(const Connection&) const = default;
};

struct Part {
    Position position;
    std::vector<Socket> sockets;
    bool foundation = false;
    std::vector<Connection> supports;
    bool operator==(const Part&) const = default;
};

using StructureSnapshot = std::map<PartId, Part>;

struct RemovalPlan {
    std::vector<PartId> requested;
    std::vector<PartId> unsupported; // 连带失撑，随请求一起拆除
    std::vector<PartId> retained;    // 失去部分直接支撑，仍然保留
    bool operator==(const RemovalPlan&) const = default;
};

// 单个结构内编号非零且唯一。宿主串行调用，所有查询结果均为值副本。
class Structure {
public:
    [[nodiscard]] ConstructionConfig config() const noexcept { return config_; }
    [[nodiscard]] bool validate_config(const ConstructionConfig& config) const noexcept;
    [[nodiscard]] bool apply_config(ConstructionConfig config) noexcept;

    [[nodiscard]] bool add_foundation(PartId id, Position position, std::vector<Socket> sockets);
    [[nodiscard]] std::optional<Position> snap(const std::vector<Connection>& targets, Position proposed) const;
    [[nodiscard]] bool connect(PartId id, std::vector<Connection> targets, Position proposed,
                               std::vector<Socket> sockets = {});
    [[nodiscard]] std::vector<Connection> supports(PartId id) const;

    [[nodiscard]] std::optional<RemovalPlan> preview_removal(std::vector<PartId> ids) const;
    [[nodiscard]] bool remove(const RemovalPlan& plan);

    [[nodiscard]] StructureSnapshot capture() const { return parts_; }
    [[nodiscard]] bool restore(StructureSnapshot snapshot);

private:
    [[nodiscard]] std::optional<Position> checked_origin(const std::vector<Connection>& targets,
                                                         std::optional<Position> origin) const;
    [[nodiscard]] bool insert_part(PartId id, Part part);

    ConstructionConfig config_;
    StructureSnapshot parts_;
    std::map<std::pair<PartId, std::uint32_t>, PartId> children_;
};

} // namespace gamekit::construction
