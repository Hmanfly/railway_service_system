// 路线推荐的值对象。库存为查询快照，购票时仍须重新校验。
#pragma once

#include "models/GraphEdge.h"

#include <QVector>

namespace rail {

struct ItineraryResult {
    QVector<GraphEdge> legs;
    QVector<int> availableSeatsByLeg;
    Money totalFare = 0; // 单人全程票价，单位为分。
    qint64 totalDurationSeconds = 0; // 含换乘等待时间。
    int transferCount = 0;
};

} // namespace rail
