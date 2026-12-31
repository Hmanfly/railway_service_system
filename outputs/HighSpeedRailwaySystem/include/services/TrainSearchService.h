// 无副作用的直达时刻与票价查询，使用独立结果链表排序。
#pragma once

#include "managers/TrainManager.h"
#include "services/TrainSearchTypes.h"

#include <functional>

namespace rail {

class TrainSearchService {
public:
    using Results = SinglyLinkedList<TrainSearchResult>;
    // 兼容第三阶段的可选附加约束。返回 true 也不能跳过实际库存校验。
    using IntervalFilter = std::function<bool(const Train &, int fromIndex, int toIndex, SeatClass)>;

    explicit TrainSearchService(const TrainManager &manager, IntervalFilter filter = {});

    // 合法但未命中返回成功和空集合。参数或车次数据异常时返回原因，不输出部分结果。
    [[nodiscard]] ServiceResult searchDirectTrains(const TrainSearchQuery &query,
                                                   QVector<TrainSearchResult> &output,
                                                   TrainSortMode mode = TrainSortMode::DepartureTime) const;

    static void sortByDepartureTime(Results &results);
    static void sortByDuration(Results &results);
    static void sortByFare(Results &results);
    static void sortByAvailability(Results &results);

private:
    const TrainManager &m_manager;
    IntervalFilter m_filter;
};

} // namespace rail
