// 类型与说明使用固定词表，写入仅面向候选日志，查询只返回值快照。
#pragma once
#include "models/OperationLogRecord.h"
#include "models/Order.h"
#include <optional>

namespace rail {
class OperationLogService final {
public:
    static QString code(OperationType type);
    static QString description(OperationType type);
    static std::optional<OperationType> parse(const QString &code);
    static QString journeyDescription(const Order &order);
    static bool successful(OperationType type);
    // 只在业务变更确定后追加，提交点之前日志不会发布。摊销 O(1)，首次分离 O(n)。
    static void append(TicketJournal &journal, OperationType type, const QDateTime &time,
                       qint64 revision, const QString &orderID = {}, const QString &waitID = {});
    // 按两类完整编号与业务类型筛选，再在独立单链表稳定归并，O(n + k log k)。
    static QVector<OperationLogRecord> query(const TicketJournal &journal, std::optional<OperationType> type = {},
                                             const QString &keyword = {}, bool newestFirst = true);
};
} // namespace rail
