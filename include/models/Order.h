// 正式订单，统一承载直达和多段行程。
#pragma once

#include "models/ChangeRecord.h"

#include "models/RefundRecord.h"
#include <optional>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace rail {

// 仅 ACTIVE 参与库存恢复。末尾追加取消状态，保持原状态的枚举值。
enum class OrderStatus { ACTIVE, REFUNDED, CANCELLED };

constexpr bool occupiesInventory(OrderStatus status) noexcept
{
    return status == OrderStatus::ACTIVE;
}

struct Order {
    QString orderID;
    QString phoneNumber;
    QDateTime createTime;
    int ticketCount = 0;
    QVector<OrderLeg> legs;
    Money totalAmount = 0;
    OrderStatus status = OrderStatus::ACTIVE;
    QVector<ChangeRecord> changeHistory;
    int expectedLegCount = 0; // 独立存储下单时的段数，能检测整个末段被截断。
    QStringList passengerNames; // 下标 i 在每段中对应 seatIDs[i]，允许乘客同名。
    QDateTime updatedAt;
    QString idempotencyKey;
    std::optional<RefundRecord> refund;
    bool legacyRefund = false; // 仅标识 v1 无凭证的历史退票，不推断退款时间或金额。
};

} // namespace rail
