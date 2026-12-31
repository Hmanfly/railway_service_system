// 每次整单替换保留原始订单段和同序的站名、时刻快照，历史查询无需回查时刻表。
#pragma once
#include "models/OrderLeg.h"
#include <QDateTime>

namespace rail {
enum class SettlementType { NoDifference, Payment, Refund };
enum class SettlementStatus { Pending, Settled, Failed };

struct LegSchedule {
    QString trainNumber, fromStation, toStation;
    QDateTime departureTime, arrivalTime;
};

struct ChangeRecord {
    QDateTime changeTime;
    QVector<OrderLeg> previousLegs;
    QVector<OrderLeg> newLegs;
    Money previousAmount = 0;
    Money newAmount = 0;
    QString changeID, orderID, idempotencyKey;
    QVector<LegSchedule> previousSchedule, newSchedule;
    Money priceDifference = 0;
    SettlementType settlementType = SettlementType::NoDifference;
    SettlementStatus settlementStatus = SettlementStatus::Pending;
    qint64 previousRevision = 0;
    qint64 committedRevision = 0;
    QByteArray confirmation;
};
} // namespace rail
