// 一次乘车的请求与分配结果。方案可丢弃，不拥有座位，也不包含交易或文件逻辑。
#pragma once

#include "models/SeatPreference.h"
#include <QStringList>

namespace rail {

struct SeatRequest {
    int fromIndex = -1;
    int toIndex = -1;
    int passengerCount = 1;
    SeatPreference preference;
};

struct SeatAllocationPlan {
    QString runID;
    int fromIndex = -1;
    int toIndex = -1;
    SeatClass seatClass = SeatClass::Second;
    int passengerCount = 0;
    QStringList selectedSeatIDs;
    bool preferencesMet = false;
    QString explanation;
};

} // namespace rail
