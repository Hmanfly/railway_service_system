// 特定运行日的列车实例，聚合有序停站、座位和相邻站间票价。
#pragma once

#include "models/Seat.h"
#include "models/StationStop.h"

#include <QDate>
#include <QMap>
#include <QVector>

namespace rail {

struct Train {
    QString runID; // 区分不同日期的同号车次，所有跨实体关联均使用它。
    QString trainNumber;
    QDate serviceDate;
    QVector<StationStop> stations;
    QVector<Seat> seats; // 乘员定额取自 seats.size()，避免两份容量失配。
    QVector<QMap<SeatClass, Money>> segmentFares; // 第 i 项对应 [i, i+1)。
};

} // namespace rail
