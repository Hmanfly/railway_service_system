// 单个座位的物理位置和运行期间的分区间占用。
#pragma once

#include "models/SeatTypes.h"

#include <QString>
#include <QVector>

namespace rail {

struct Seat {
    QString seatID;
    int carriageNumber = 0;
    int rowNumber = 0;
    QString seatLabel;
    SeatClass seatClass = SeatClass::Second;
    SeatPosition seatPosition = SeatPosition::Window;

    // 第 i 项只覆盖第 i 站至第 i+1 站，空字符串表示空闲。
    // 装载后长度应为站数减一。由有效订单重建，不作为独立库存持久化。
    QVector<QString> occupiedByOrderID;
};

} // namespace rail
