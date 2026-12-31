// 一条有向边代表在同一运行实例中连续乘坐的一整个区间。边不持有可变库存。
#pragma once
#include "models/GraphEdge.h"

namespace rail {
struct TrainEdge {
    GraphEdge leg; // trainRunID 即 Train::runID，含站名、站序、实际时刻和单人整数分票价。
    QString trainNumber;
    SeatClass seatClass = SeatClass::Second;
    qsizetype runIndex = -1; // 仅用于本次建图的车次快照，不跨查询复用。
};
} // namespace rail
