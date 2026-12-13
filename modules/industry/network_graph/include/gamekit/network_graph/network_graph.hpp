#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace gamekit::network_graph {

using NodeId = std::uint64_t;
using EdgeId = std::uint64_t;

struct Edge {
    EdgeId id = 0;
    NodeId from = 0;
    NodeId to = 0;
    std::int64_t cost = 0;
    std::int64_t capacity = 0;
    bool directed = false;
    bool open = true;
    bool operator==(const Edge&) const = default;
};

struct NetworkGraphConfig {
    std::vector<NodeId> nodes;
    std::vector<Edge> edges;
    bool operator==(const NetworkGraphConfig&) const = default;
};

struct Path {
    std::vector<NodeId> nodes;
    std::vector<EdgeId> edges;
    std::int64_t cost = 0;
    std::optional<std::int64_t> bottleneck; // 起终点相同时不经过任何边

private:
    friend class NetworkGraph;
    struct Revision {};
    std::shared_ptr<const Revision> revision_;
};

// 同一实例串行调用。节点和边的编号在图内各自唯一且非零。查询结果均为值副本。
class NetworkGraph {
public:
    NetworkGraph() = default;
    NetworkGraph(const NetworkGraph&) = delete;
    NetworkGraph& operator=(const NetworkGraph&) = delete;

    [[nodiscard]] NetworkGraphConfig config() const { return config_; }
    [[nodiscard]] bool validate_config(const NetworkGraphConfig& config) const;
    [[nodiscard]] bool apply_config(NetworkGraphConfig config);
    [[nodiscard]] bool set_open(EdgeId edge, bool open);

    // 图只保存当前配置（含开闭状态），恢复时重建索引。
    [[nodiscard]] NetworkGraphConfig capture() const { return config_; }
    [[nodiscard]] bool restore(NetworkGraphConfig snapshot);

    // 弱连通分区忽略方向，路径遵守方向。两者都跳过关闭和零容量的边。
    [[nodiscard]] std::vector<std::vector<NodeId>> weak_components() const;
    [[nodiscard]] std::optional<Path> shortest_path(NodeId from, NodeId to,
                                                    std::int64_t min_capacity = 1) const;
    // 检查查询时的图版本，调用方自行改写的结果内容不在检查范围内。
    [[nodiscard]] bool is_current(const Path& path) const noexcept {
        return revision_ && path.revision_ == revision_;
    }

private:
    NetworkGraphConfig config_;
    std::map<NodeId, std::vector<std::size_t>> incident_;
    std::shared_ptr<const Path::Revision> revision_;
};

} // namespace gamekit::network_graph
