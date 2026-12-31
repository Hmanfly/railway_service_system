// 退票、改签事务内持久化，提交后可发出相同编号的唤醒通知。消费者必须重新查库存，不能靠累计事件维护余票。
#pragma once

#include "models/SeatTypes.h"
#include <QDateTime>
#include <QStringList>
#include <QVector>

namespace rail {
struct ReleasedInterval {
    QString runID;
    int fromIndex;
    int toIndex;
    SeatClass seatClass;
    QStringList seatIDs;
};

struct InventoryChangeEvent {
    enum class Type { WholeOrderRefund, JourneyChange };
    Type type = Type::WholeOrderRefund;
    QString eventID; // 以退款或改签凭证号标识本次净释放。
    QString orderID;
    QVector<ReleasedInterval> intervals;
    qint64 revision = 0;
    QDateTime committedAt; // 注入时钟下本次提交的业务时间，与状态文件一致。
};
} // namespace rail
