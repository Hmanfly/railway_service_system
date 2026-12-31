// 同一事务追加的结构化日志。不记录手机号、乘客、请求键及原始异常文本。
#pragma once
#include "models/InventoryChangeEvent.h"

namespace rail {
enum class OperationType {
    Booking, Refund, Created, Cancelled, Expired, Fulfilled, Failed, EventProcessed, Skipped, Change
};

struct OperationLogRecord {
    QString logID;
    OperationType operationType = OperationType::Booking;
    QDateTime operationTime;
    QString orderID;
    QString waitOrderID;
    QString description;
    bool success = false;
    qint64 revision = 0;
};

struct TicketJournal {
    QVector<InventoryChangeEvent> pending;
    QStringList processed;
    QVector<OperationLogRecord> logs;
};
} // namespace rail
