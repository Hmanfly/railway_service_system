// 改签沿用购票请求的逐段偏好、手选座位、乘客名单和报价快照。
#pragma once
#include "services/BookingService.h"

namespace rail {
struct ChangeRequest {
    QString orderID;
    BookingRequest replacement;
    bool allowEndpointChange=false; // 默认保留原起讫约束，由选路页显式授权变更。
};

struct ChangePreview {
    Order original;
    ChangeRecord proposal; // 编号为预分配 UUID，成交前不写入任何凭证。
    QVector<int> availableSeats;
    QDateTime cutoff;
};

struct SettlementResult {
    SettlementType type = SettlementType::NoDifference;
    SettlementStatus status = SettlementStatus::Pending;
    Money difference = 0;
    Money additionalPayment = 0;
    Money additionalRefund = 0;
};
} // namespace rail
