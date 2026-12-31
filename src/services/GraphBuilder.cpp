// 每趟车的 i < j 对应一条不下车的乘车边。图和库存分离，不能由边数推断余票。
#include "services/GraphBuilder.h"
#include "infrastructure/JsonDataStore.h"
#include "services/OrderRules.h"
#include <limits>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;

// 固定上车站，向后每走一站只增加一个区间的票价。k 站生成 k(k-1)/2 条边，
// 时间和存储均 O(k²)，避免对每条边重新累加整个区间导致 O(k³)。
ServiceResult appendRun(const Train &train, qsizetype runIndex, SeatClass type, StationGraph &graph,
                        const std::function<bool()> &stop)
{
    for (const auto &station : train.stations) graph.addStation(station.stationName);
    // 已有车次校验保证所有相邻区间提供一致的席别。缺少本席别不影响其他列车。
    if (!train.segmentFares.first().contains(type)) return {Code::Success, {}};
    for (int i = 0; i + 1 < train.stations.size(); ++i) {
        const auto &from = train.stations.at(i);
        Money price = 0;
        for (int j = i + 1; j < train.stations.size(); ++j) {
            if (stop && stop()) return {Code::InUse, "建图已中止"};
            Money segment = 0;
            auto result = orders::sumFare(train, j - 1, j, type, segment);
            if (!result.ok()) return result;
            if (segment > std::numeric_limits<Money>::max() - price)
                return {Code::InvalidData, "乘车区间票价溢出"};
            price += segment;
            const auto &to = train.stations.at(j);
            GraphEdge leg{train.runID, from.stationName, to.stationName, i, j,
                          from.departureTime, to.arrivalTime, price};
            result = graph.addEdge({leg, train.trainNumber, type, runIndex});
            if (!result.ok()) return result;
        }
    }
    return {Code::Success, {}};
}
} // namespace

ServiceResult GraphBuilder::build(const QVector<Train> &runs, SeatClass type, StationGraph &output,
                                  const std::function<bool()> &stop)
{
    if (type < SeatClass::Second || type > SeatClass::Business)
        return {Code::InvalidQuery, "未知席别"};
    // 复用静态值校验，拒绝重复运行实例、同车重名站、无效时刻或价格。没有文件访问。
    if (auto result = JsonDataStore::validateTrainData(runs); !result.ok()) return result;
    StationGraph graph;
    for (qsizetype i = 0; i < runs.size(); ++i) {
        if (auto result = appendRun(runs.at(i), i, type, graph, stop); !result.ok()) return result;
    }
    output = std::move(graph);
    return {Code::Success, {}};
}

ServiceResult GraphBuilder::build(const TrainManager &manager, SeatClass type, StationGraph &output)
{
    return build(manager.getAllTrains(), type, output);
}
} // namespace rail
