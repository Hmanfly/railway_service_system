// 在完整区间边组成的图上做有界 DFS。回溯仅撤销本分支的标记，平行边可独立参与后续路线。
#include "services/TransferSearchService.h"
#include "services/GraphBuilder.h"
#include "managers/SeatAllocator.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include "structures/SinglyLinkedList.h"
#include <QSet>
#include <QElapsedTimer>
#include <limits>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;

ServiceResult validate(const TransferSearchQuery &q, const SystemSettings &settings)
{
    if (q.mode != TransferMode::AvailableOnly && q.mode != TransferMode::IncludeWaitlist)
        return {Code::InvalidQuery, "未知换乘查询模式"};
    if (q.budget.maxExpandedStates < 0 || q.budget.searchTimeoutMs < 0 || q.budget.maxJourneyMinutes <= 0)
        return {Code::InvalidQuery, "搜索预算不能为负，旅行时长必须为正"};
    if (q.startStation.isEmpty() || q.endStation.isEmpty() || q.startStation == q.endStation)
        return {Code::InvalidQuery, "请填写两个不同的出发站和到达站"};
    if (!q.serviceDate.isValid() || !q.earliestDeparture.isValid())
        return {Code::InvalidQuery, "上车日期或最早出发时间无效"};
    if (q.passengerCount < 1 || q.passengerCount > orders::maxPassengers)
        return {Code::InvalidQuery, "乘车人数须为 1 至 99 人"};
    if (q.maxTransfers.value_or(settings.maxTransfers) < 0 || q.minTransferMinutes.value_or(settings.minTransferMinutes) < 0
        || settings.maxSearchResults <= 0)
        return {Code::InvalidQuery, "换乘次数和间隔须非负，结果上限须为正整数"};
    return {Code::Success, {}};
}

// 只比较所选主键，相同时两个方向均为 false，单链表稳定归并保留 DFS 顺序。
// 耗时包括等车，比较到毫秒。人数对本次查询固定，单人价与全员总价排序相同。
bool earlier(const TransferRoute &a, const TransferRoute &b, TransferSortMode mode)
{
    const auto &x = a.itinerary;
    const auto &y = b.itinerary;
    switch (mode) {
    case TransferSortMode::Arrival:
        return x.legs.last().arrivalTime < y.legs.last().arrivalTime;
    case TransferSortMode::Duration:
        return x.legs.first().departureTime.msecsTo(x.legs.last().arrivalTime)
               < y.legs.first().departureTime.msecsTo(y.legs.last().arrivalTime);
    case TransferSortMode::Fare: return x.totalFare < y.totalFare;
    case TransferSortMode::Transfers: return x.transferCount < y.transferCount;
    }
    return false;
}

// 取消和超时从建图起生效。按实际尝试的出边计费，无法到达的稠密图也有上界。
struct SearchProgress {
    explicit SearchProgress(const SearchBudget &limits) : budget(limits) { timer.start(); }
    bool stopped()
    {
        if (budget.cancelled && budget.cancelled->load()) state = SearchCompletion::CANCELLED;
        else if (timer.elapsed() >= budget.searchTimeoutMs) state = SearchCompletion::TRUNCATED;
        return state != SearchCompletion::COMPLETE;
    }
    bool expand(qsizetype depth)
    {
        if (stopped()) return false;
        // 额外保护递归栈。即使传入极大的换乘次数也不能无界递归。
        if (expanded >= budget.maxExpandedStates || depth >= 64) {
            state = SearchCompletion::TRUNCATED;
            return false;
        }
        ++expanded;
        return true;
    }
    const SearchBudget &budget;
    QElapsedTimer timer;
    SearchCompletion state = SearchCompletion::COMPLETE;
    qint64 expanded = 0;
};

// 单次递归的可变状态。图与车次快照同源，边索引只在本次搜索内使用。
class RouteExplorer {
public:
    RouteExplorer(const StationGraph &graph, const TransferSnapshot &snapshot, const TransferSearchQuery &query,
                  SearchProgress &progress)
        : m_graph(graph), m_snapshot(snapshot), m_query(query), m_distance(graph.minimumLegsTo(query.endStation)),
          m_maxLegs(qint64(query.maxTransfers.value_or(snapshot.settings.maxTransfers)) + 1),
          m_minWaitMs(qint64(query.minTransferMinutes.value_or(snapshot.settings.minTransferMinutes)) * 60000),
          m_limit(snapshot.settings.maxSearchResults), m_progress(progress)
    {
        m_path.seatClass = query.seatClass;
        m_path.passengerCount = query.passengerCount;
    }

    ServiceResult run(TransferSearchResults &output, TransferSortMode mode)
    {
        m_visited.insert(m_query.startStation);
        visit(m_query.startStation);
        if (!m_status.ok()) return m_status;
        // 显示数不参与遍历。全体 R 条候选稳定归并后再取前 K 条，时间 O(R log R)，归并栈 O(log R)。
        m_found.mergeSort([mode](const auto &a, const auto &b) { return earlier(a, b, mode); });
        TransferSearchResults result;
        m_progress.stopped();
        result.completion = m_progress.state;
        result.expandedStates = m_progress.expanded;
        if (result.completion == SearchCompletion::CANCELLED) {
            output = std::move(result);
            return m_status;
        }
        result.matchCount = m_found.size();
        result.limitReached = result.matchCount > m_limit;
        m_found.forEach([&](const TransferRoute &route) {
            if (result.routes.size() < m_limit) result.routes.append(route);
        });
        output = std::move(result);
        return m_status;
    }

private:

    // 从当前站走一条边后，终点最少还需多少段？下界超过预算时不必枚举该子树。
    bool reachable(const QString &name, qint64 remaining) const
    {
        const auto it = m_distance.constFind(name);
        return it != m_distance.cend() && it.value() <= remaining;
    }

    // 不下车的沿途站不计作换乘，但仍然经过，不能绕回已走过的站点或越过终点再折返。
    bool crossesVisited(const Train &train, const GraphEdge &leg) const
    {
        for (int i = leg.fromIndex + 1; i <= leg.toIndex; ++i) {
            const auto &name = train.stations.at(i).stationName;
            if (m_visited.contains(name) || (name == m_query.endStation && i != leg.toIndex)) return true;
        }
        return false;
    }

    // 首段约束实际上车日和本站最早出发时刻，后续各段只比较绝对时间。
    // 等候毫秒数 >= 最短分钟数 × 60000，跨日、时区偏移及不足 1 秒的边界均不截断。
    bool timeFits(const GraphEdge &leg) const
    {
        const auto &legs = m_path.itinerary.legs;
        const auto &start = legs.isEmpty() ? leg.departureTime : legs.first().departureTime;
        if (start.msecsTo(leg.arrivalTime) > qint64(m_query.budget.maxJourneyMinutes) * 60000) return false;
        if (legs.isEmpty()) {
            if (m_snapshot.now.msecsTo(leg.departureTime) <= qint64(m_snapshot.settings.departureCutoffMinutes) * 60000)
                return false;
            auto earliest = leg.departureTime;
            earliest.setTime(m_query.earliestDeparture);
            return leg.departureTime.date() == m_query.serviceDate && earliest.isValid()
                   && leg.departureTime >= earliest;
        }
        return legs.last().arrivalTime.msecsTo(leg.departureTime) >= m_minWaitMs;
    }

    // 剩余段数每层递减，命中目标立即收集并回溯。不能以已发现路线数量剪枝，最优解可能是最后一条出边。
    // 最大出度 b、深度 d 时最坏 O(b^d) 个分支，另计每条边的区间检查。递归栈 O(d)。
    void visit(const QString &station)
    {
        const qint64 remaining = m_maxLegs - m_path.itinerary.legs.size();
        if (remaining <= 0 || !reachable(station, remaining)) return;
        m_graph.station(station)->outgoing.forEach([&](const TrainEdge &edge) {
            if (!m_status.ok() || !m_progress.expand(m_path.itinerary.legs.size())) return;
            const auto &leg = edge.leg;
            if (!reachable(leg.toStation, remaining - 1) || m_usedRuns.contains(leg.trainRunID)) return;
            if (!timeFits(leg)) return;
            const auto &train = m_snapshot.runs.at(edge.runIndex);
            if (crossesVisited(train, leg)) return;
            // 只在本次只读快照内按边复用统计，下一次查询必须重算。检查完整区间，
            // 禁止用各段余票最小值代替同一物理座位的全程可用性。
            int available = m_availability.value(&edge, -1);
            if (available < 0) {
                m_status = SeatAllocator::countAvailableSeats(train, leg.fromIndex, leg.toIndex, edge.seatClass, available);
                if (!m_status.ok()) return;
                m_availability.insert(&edge, available);
            }
            if (available < m_query.passengerCount) {
                if (m_query.mode == TransferMode::AvailableOnly) return;
                // 永久缺少席别或物理容量不足时，释放全部库存也无法兑现。
                int capacity = 0;
                for (const auto &seat : train.seats)
                    if (seat.seatClass == edge.seatClass) ++capacity;
                if (capacity < m_query.passengerCount) return;
            }
            extend(edge, train, available);
        });
    }

    // 加入一段，递归完成后对称撤销车次、经过站点、价格及路线。不同兄弟分支互不污染。
    void extend(const TrainEdge &edge, const Train &train, int available)
    {
        auto &path = m_path.itinerary;
        const auto &leg = edge.leg;
        if (leg.fare > std::numeric_limits<Money>::max() - path.totalFare) {
            m_status = {Code::InvalidData, "全程票价超过可表示范围"};
            return;
        }
        m_usedRuns.insert(leg.trainRunID);
        for (int i = leg.fromIndex + 1; i <= leg.toIndex; ++i) m_visited.insert(train.stations.at(i).stationName);
        path.legs.append(leg);
        path.availableSeatsByLeg.append(available);
        path.totalFare += leg.fare;
        m_path.trainNumbers.append(edge.trainNumber);
        if (leg.toStation == m_query.endStation) collect();
        else visit(leg.toStation);
        m_path.trainNumbers.removeLast();
        path.totalFare -= leg.fare;
        path.legs.removeLast();
        path.availableSeatsByLeg.removeLast();
        for (int i = leg.fromIndex + 1; i <= leg.toIndex; ++i) m_visited.remove(train.stations.at(i).stationName);
        m_usedRuns.remove(leg.trainRunID);
    }

    void collect()
    {
        // 在排序和截取之前排除直达，防止直达占满展示名额。
        if (m_query.transfersOnly && m_path.itinerary.legs.size() < 2) return;
        TransferRoute result = m_path;
        auto &trip = result.itinerary;
        if (trip.totalFare > std::numeric_limits<Money>::max() / m_query.passengerCount) {
            m_status = {Code::InvalidData, "全员合计票价超过可表示范围"};
            return;
        }
        result.status = RouteStatus::AVAILABLE;
        for (int available : trip.availableSeatsByLeg) {
            const bool enough = available >= result.passengerCount;
            result.legStatus.append(enough ? RouteStatus::AVAILABLE : RouteStatus::WAITLIST_REQUIRED);
            if (!enough) result.status = RouteStatus::WAITLIST_REQUIRED;
        }
        if (result.status == RouteStatus::WAITLIST_REQUIRED) {
            const auto valid = DeadlineService::calculateDeadline(m_snapshot.now, trip.legs.first().departureTime,
                                                                  m_snapshot.settings, result.waitDeadline);
            if (!valid.ok()) return;
        }
        result.groupFare = trip.totalFare * m_query.passengerCount;
        trip.transferCount = int(trip.legs.size() - 1);
        trip.totalDurationSeconds = trip.legs.first().departureTime.secsTo(trip.legs.last().arrivalTime);
        m_found.pushBack(std::move(result));
    }

    const StationGraph &m_graph;
    const TransferSnapshot &m_snapshot;
    const TransferSearchQuery &m_query;
    const QHash<QString, int> m_distance;
    const qint64 m_maxLegs;
    const qint64 m_minWaitMs;
    const int m_limit;
    SearchProgress &m_progress;
    QSet<QString> m_usedRuns, m_visited;
    QHash<const TrainEdge *, int> m_availability; // 图只读且生命周期长于本次 DFS。
    TransferRoute m_path;
    SinglyLinkedList<TransferRoute> m_found;
    ServiceResult m_status{Code::Success, {}};
};
} // namespace

TransferSearchService::TransferSearchService(const TrainManager &manager, SystemSettings settings,
                                             std::function<QDateTime()> clock)
    : m_manager(manager), m_settings(std::move(settings)), m_clock(std::move(clock)) {}

ServiceResult TransferSearchService::search(const TransferSearchQuery &input, TransferSearchResults &output,
                                             TransferSortMode mode) const
{
    return searchSnapshot({m_manager.getAllTrains(), m_settings, m_clock()}, input, output, mode);
}

ServiceResult TransferSearchService::searchSnapshot(const TransferSnapshot &snapshot,
    const TransferSearchQuery &input, TransferSearchResults &output, TransferSortMode mode)
{
    if (!snapshot.now.isValid() || snapshot.settings.departureCutoffMinutes < 0)
        return {Code::InvalidData, "无效售票时间或截止规则"};
    if (mode < TransferSortMode::Arrival || mode > TransferSortMode::Transfers)
        return {Code::InvalidQuery, "未知路线排序方式"};
    auto query = input;
    query.startStation = query.startStation.trimmed();
    query.endStation = query.endStation.trimmed();
    if (auto check = validate(query, snapshot.settings); !check.ok()) return check;
    const auto &runs = snapshot.runs;
    SearchProgress progress(query.budget);
    StationGraph graph;
    const auto stop = [&] { return progress.stopped(); };
    const auto built = GraphBuilder::build(runs, query.seatClass, graph, stop);
    if (stop()) {
        output = {};
        output.completion = progress.state;
        return {Code::Success, {}};
    }
    if (!built.ok()) return built;
    return RouteExplorer(graph, snapshot, query, progress).run(output, mode);
}
} // namespace rail
