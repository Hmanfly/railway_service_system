// 直达查询的输入与只读结果。余票对应所选席别和完整乘车区间。
#pragma once

#include "models/SeatTypes.h"

#include <QDateTime>
#include <QString>

namespace rail {

enum class TrainSortMode { DepartureTime, Duration, Fare, Availability };
enum class TrainSearchMode { AvailableOnly, Timetable };

struct TrainSearchQuery {
    QString startStation;
    QString endStation;
    QDate serviceDate; // 旅客上车日，可能晚于 Train::serviceDate。
    SeatClass seatClass = SeatClass::Second;
    int passengerCount = 1;
    TrainSearchMode mode = TrainSearchMode::AvailableOnly;
    bool openForSaleOnly = false;
};

struct TrainSearchResult {
    QString runID;
    QString trainNumber;
    QString fromStation;
    QString toStation;
    int fromIndex = -1;
    int toIndex = -1;
    QDateTime departureTime;
    QDateTime arrivalTime;
    double durationMinutes = 0; // 保留不足一分钟的部分，排序时不取整。
    Money totalFare = 0; // 指定席别、单人、全区间，单位为分。
    int availableSeatCount = 0;
    bool satisfiesPassengerCount = false;
};

} // namespace rail
