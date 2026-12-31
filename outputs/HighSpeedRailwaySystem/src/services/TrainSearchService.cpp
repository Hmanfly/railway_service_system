// 按上车日期匹配直达区间，在同一席别内累加票价，复用稳定的节点归并排序。
#include "services/TrainSearchService.h"
#include "managers/SeatAllocator.h"

#include "services/OrderRules.h"
#include <utility>

namespace rail {
namespace {

using Code = ServiceResult::Code;

ServiceResult validateQuery(const TrainSearchQuery &query)
{
    if (query.startStation.isEmpty() || query.endStation.isEmpty())
        return {Code::InvalidQuery, "请填写出发站和到达站"};
    if (query.startStation == query.endStation)
        return {Code::InvalidQuery, "出发站与到达站不能相同"};
    if (!query.serviceDate.isValid())
        return {Code::InvalidQuery, "请选择有效的乘车日期"};
    if (query.passengerCount <= 0)
        return {Code::InvalidQuery, "乘车人数必须大于零"};
    if (query.mode != TrainSearchMode::AvailableOnly && query.mode != TrainSearchMode::Timetable)
        return {Code::InvalidQuery, "未知查询模式"};
    if (query.seatClass != SeatClass::Second && query.seatClass != SeatClass::First
        && query.seatClass != SeatClass::Business)
        return {Code::InvalidQuery, "未知席别"};
    return {Code::Success, {}};
}

// 一次扫描定位上下车站。逆向、缺站、日期不符或未提供该席别均不构成直达结果。
ServiceResult collect(const Train &train, const TrainSearchQuery &query,
                      const TrainSearchService::IntervalFilter &filter,
                      TrainSearchService::Results &results)
{
    int from = -1;
    int to = -1;
    for (int i = 0; i < train.stations.size(); ++i) {
        const auto &name = train.stations[i].stationName;
        if (name == query.startStation)
            from = i;
        if (name == query.endStation) {
            to = i;
            break;
        }
    }
    if (from < 0 || to <= from)
        return {Code::Success, {}};

    const auto &departure = train.stations[from].departureTime;
    const auto &arrival = train.stations[to].arrivalTime;
    if (!departure.isValid() || !arrival.isValid() || arrival <= departure)
        return {Code::InvalidData, train.runID + " 的区间到发时刻无效"};
    if (departure.date() != query.serviceDate)
        return {Code::Success, {}};

    Money total = 0;
    const auto fare = orders::sumFare(train, from, to, query.seatClass, total);
    if (fare.code == Code::NotFound)
        return {Code::Success, {}};
    if (!fare.ok())
        return fare;
    // 对同一物理座位逐段核验。完整时刻模式只放宽人数过滤，仍须取得可信的库存。
    int available = 0;
    const auto inventory = SeatAllocator::countAvailableSeats(train, from, to, query.seatClass, available);
    if (!inventory.ok())
        return inventory;
    const bool enough = available >= query.passengerCount;
    if (!enough && query.mode == TrainSearchMode::AvailableOnly)
        return {Code::Success, {}};
    if (filter && !filter(train, from, to, query.seatClass))
        return {Code::Success, {}};

    // QDateTime 以绝对时间求差，自动处理跨日和偏移量。直接相减钟面时间会丢失日期。
    const double minutes = departure.msecsTo(arrival) / 60000.0;
    results.pushBack({train.runID, train.trainNumber, query.startStation, query.endStation,
                      from, to, departure, arrival, minutes, total, available, enough});
    return {Code::Success, {}};
}

} // namespace

TrainSearchService::TrainSearchService(const TrainManager &manager, IntervalFilter filter)
    : m_manager(manager), m_filter(std::move(filter))
{
}

ServiceResult TrainSearchService::searchDirectTrains(const TrainSearchQuery &input,
                                                     QVector<TrainSearchResult> &output,
                                                     TrainSortMode mode) const
{
    auto query = input;
    query.startStation = input.startStation.trimmed();
    query.endStation = input.endStation.trimmed();
    if (auto check = validateQuery(query); !check.ok())
        return check;

    Results results;
    for (const auto &train : m_manager.getAllTrains()) {
        if (auto result = collect(train, query, m_filter, results); !result.ok())
            return result;
    }
    switch (mode) {
    case TrainSortMode::DepartureTime: sortByDepartureTime(results); break;
    case TrainSortMode::Duration: sortByDuration(results); break;
    case TrainSortMode::Fare: sortByFare(results); break;
    case TrainSortMode::Availability: sortByAvailability(results); break;
    default: return {Code::InvalidQuery, "未知排序方式"};
    }

    output.clear();
    output.reserve(static_cast<qsizetype>(results.size()));
    results.forEach([&](const TrainSearchResult &item) { output.append(item); });
    return {Code::Success, {}};
}

// 仅比较指定主键，使用严格关系。相等时 mergeSort 先取左段，保留原文件顺序。
void TrainSearchService::sortByDepartureTime(Results &results)
{
    results.mergeSort([](const auto &left, const auto &right) {
        return left.departureTime < right.departureTime;
    });
}

void TrainSearchService::sortByDuration(Results &results)
{
    results.mergeSort([](const auto &left, const auto &right) {
        return left.durationMinutes < right.durationMinutes;
    });
}

void TrainSearchService::sortByFare(Results &results)
{
    results.mergeSort([](const auto &left, const auto &right) {
        return left.totalFare < right.totalFare;
    });
}

void TrainSearchService::sortByAvailability(Results &results)
{
    results.mergeSort([](const auto &left, const auto &right) {
        return left.availableSeatCount > right.availableSeatCount;
    });
}

} // namespace rail
