// 只存站点和邻接链。QHash 仅按名称找顶点，出边按车次快照顺序稳定尾插。
#pragma once
#include "common/ServiceResult.h"
#include "structures/StationNode.h"
#include <QHash>
#include <deque>

namespace rail {
class StationGraph final {
public:
    StationGraph() = default;
    StationGraph(const StationGraph &) = delete;
    StationGraph &operator=(const StationGraph &) = delete;
    StationGraph(StationGraph &&) = default;
    StationGraph &operator=(StationGraph &&) = default;

    // 空名或已有站点不重复插入，返回 false。跨车次共站时原有边全部保留。
    bool addStation(const QString &name);
    // 两个端点须已注册。允许同向平行边，区分实际运行实例。期望 O(1)。
    [[nodiscard]] ServiceResult addEdge(const TrainEdge &edge);
    // 返回只读借用，未命中返回空。图被替换或析构后失效。
    [[nodiscard]] const StationNode *station(const QString &name) const;
    [[nodiscard]] qsizetype stationCount() const { return m_index.size(); }
    [[nodiscard]] qsizetype edgeCount() const { return m_edges; }
    // 忽略时刻和库存，从终点反查最少乘车段数。无路径的站不在表中。
    [[nodiscard]] QHash<QString, int> minimumLegsTo(const QString &target) const;
private:
    std::deque<StationNode> m_stations; // 顶点仅在尾部增加，已有顶点的地址稳定。
    QHash<QString, std::size_t> m_index;
    qsizetype m_edges = 0;
};
} // namespace rail
