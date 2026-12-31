// 指定行程的候补请求，不提前拥有座位。
#pragma once

#include "models/GraphEdge.h"
#include "models/SeatPreference.h"

#include <QVector>
#include <QStringList>

namespace rail {

enum class WaitStatus { WAITING, FULFILLED, CANCELLED, EXPIRED, FAILED };

struct WaitOrder {
    QString waitID;
    QString phoneNumber;
    qint64 sequenceNumber = 0; // 入队后保持原提交序号。
    QDateTime createTime;
    QDateTime deadline;
    int ticketCount = 0;
    QVector<GraphEdge> requestedLegs;
    QStringList trainNumbers; // 与行程同序的车次编号快照。
    SeatPreference seatPreference; // 首段偏好，保留已有接口。
    WaitStatus status = WaitStatus::WAITING;
    QString fulfilledOrderID; // 仅兑现后关联正式订单。
    QStringList passengerNames;
    int expectedLegCount = 0;
    QVector<SeatPreference> furtherPreferences;
    QDateTime updatedAt;
    QDateTime lastAttemptAt;
    qint64 attemptCount = 0;
    qint64 bypassCount = 0;
    QString idempotencyKey;
    QString lastFailureReason;
    int maxWaitMinutes = 0; // 提交时的规则快照，设置变化不追溯修改已确认的期限。
    int departureCutoffMinutes = 0;

    // GraphEdge 已保存站名、时刻、索引与单人报价。偏好和行程通过同一入口追加。
    void appendLeg(const GraphEdge &edge, const SeatPreference &preference)
    {
        if (requestedLegs.isEmpty()) seatPreference = preference;
        else furtherPreferences.append(preference);
        requestedLegs.append(edge);
    }

    const SeatPreference &preferenceAt(qsizetype index) const
    {
        return index == 0 ? seatPreference : furtherPreferences.at(index - 1);
    }
};

} // namespace rail
