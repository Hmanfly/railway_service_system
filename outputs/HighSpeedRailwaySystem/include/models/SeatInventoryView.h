// 库存只读投影。局部编号用于区分相邻区间的不同订单，界面不获取真实订单号。
#pragma once

#include "models/SeatTypes.h"
#include <QStringList>
#include <QVector>

namespace rail {

struct SeatInventoryRow {
    int carriageNumber = 0;
    QString seatID;
    QVector<int> owners; // 0 空闲，正整数是本张矩阵内按首次出现顺序分配的显示编号。
    bool available = false;
    int rowNumber = 0;
    QString seatLabel{};
    SeatPosition position = SeatPosition::Middle;
};

struct SeatInventoryView {
    QString runID;
    QString trainNumber;
    QStringList stations;
    SeatClass seatClass = SeatClass::Second;
    int fromIndex = -1;
    int toIndex = -1;
    int availableSeatCount = 0;
    QVector<SeatInventoryRow> rows;
};

} // namespace rail
