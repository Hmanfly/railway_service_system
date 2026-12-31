// 一条有向乘车边。旅客不下车时经过多个停靠站也只形成一段行程。
#pragma once

#include "models/SeatTypes.h"

#include <QDateTime>
#include <QString>
#include <optional>

namespace rail {

struct GraphEdge {
    QString trainRunID;
    QString fromStation;
    QString toStation;
    int fromIndex = -1;
    int toIndex = -1;
    QDateTime departureTime;
    QDateTime arrivalTime;
    Money fare = 0;

    // 从本段的两端时刻计算实际秒数。时刻缺失或非正时长返回空值。
    [[nodiscard]] std::optional<qint64> durationSeconds() const;
};

} // namespace rail
