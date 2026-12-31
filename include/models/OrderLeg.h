// 正式订单中的一次乘车，保存分配结果和成交时的单张票价。
#pragma once

#include "models/SeatTypes.h"

#include <QString>
#include <QVector>

namespace rail {

struct OrderLeg {
    QString runID;
    int fromIndex = -1;
    int toIndex = -1; // 区间为 [fromIndex, toIndex)，-1 表示尚未指定。
    QVector<QString> seatIDs;
    Money farePerTicket = 0;
    SeatClass seatClass = SeatClass::Second;
};

} // namespace rail
