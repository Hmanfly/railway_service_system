// 整单退票凭证。原成交额和购票请求键始终由 Order 独立保留。
#pragma once

#include "models/SeatTypes.h"
#include <QDateTime>
#include <QString>

namespace rail {
struct RefundRecord {
    QString refundID;
    QString orderID;
    QDateTime refundTime;
    Money refundAmount = 0;
    int refundedTicketCount = 0;
    QString idempotencyKey;
};
} // namespace rail
