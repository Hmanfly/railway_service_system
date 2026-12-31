// 列车的一次停靠。始发站可缺到站时间，终点站可缺发车时间。
#pragma once

#include <QDateTime>
#include <QString>

namespace rail {

struct StationStop {
    QString stationName;
    QDateTime arrivalTime;
    QDateTime departureTime;
};

} // namespace rail
