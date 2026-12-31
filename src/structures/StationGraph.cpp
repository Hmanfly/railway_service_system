// 邻接表的正反向索引同步建立。查站无需遍历全图，遍历邻居只沿自写单链表前进。
#include "structures/StationGraph.h"
#include "structures/LinkedQueue.h"

namespace rail {
using Code = ServiceResult::Code;

bool StationGraph::addStation(const QString &name)
{
    if (name.isEmpty() || name != name.trimmed() || m_index.contains(name)) return false;
    m_index.insert(name, m_stations.size());
    m_stations.push_back({name, {}, {}});
    return true;
}

const StationNode *StationGraph::station(const QString &name) const
{
    const auto found = m_index.constFind(name);
    return found == m_index.cend() ? nullptr : &m_stations.at(found.value());
}

ServiceResult StationGraph::addEdge(const TrainEdge &edge)
{
    const auto &leg = edge.leg;
    auto from = m_index.constFind(leg.fromStation);
    auto to = m_index.constFind(leg.toStation);
    if (from == m_index.cend() || to == m_index.cend())
        return {Code::NotFound, "乘车边引用未登记站点"};
    if (from == to || leg.fromIndex < 0 || leg.toIndex <= leg.fromIndex)
        return {Code::InvalidInterval, "乘车边的起终站或站序无效"};
    if (edge.runIndex < 0 || leg.trainRunID.trimmed().isEmpty() || edge.trainNumber.trimmed().isEmpty()
        || !leg.durationSeconds() || leg.fare <= 0 || edge.seatClass < SeatClass::Second
        || edge.seatClass > SeatClass::Business)
        return {Code::InvalidData, "乘车边的车次、时刻、席别或票价无效"};
    m_stations.at(from.value()).outgoing.pushBack(edge);
    m_stations.at(to.value()).predecessors.pushBack(leg.fromStation);
    ++m_edges;
    return {Code::Success, {}};
}

// 反向 BFS 的每层多乘一趟车。忽略了时刻、已用车次和库存，得到的段数只可能偏小，
// 所以下界仍超出剩余预算时可以安全剪枝。期望 O(V+E) 时间，额外 O(V) 空间。
QHash<QString, int> StationGraph::minimumLegsTo(const QString &target) const
{
    QHash<QString, int> distance;
    if (!station(target)) return distance;
    LinkedQueue<QString> frontier;
    distance.insert(target, 0);
    frontier.enqueue(target);
    while (const auto next = frontier.dequeue()) {
        const int steps = distance.value(*next) + 1;
        station(*next)->predecessors.forEach([&](const QString &name) {
            if (distance.contains(name)) return;
            distance.insert(name, steps);
            frontier.enqueue(name);
        });
    }
    return distance;
}
} // namespace rail
