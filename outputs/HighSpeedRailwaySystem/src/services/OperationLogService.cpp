// 只记录可公开追踪的业务类型和关联编号。描述不拼接任何表单内容。
#include "services/OperationLogService.h"
#include "structures/SinglyLinkedList.h"
#include <QUuid>

namespace rail {
namespace {
struct Entry { OperationType type; const char *code; const char *label; };
constexpr Entry entries[] = {
    {OperationType::Booking, "BOOKING_SUCCESS", "购票成功"},
    {OperationType::Refund, "REFUND_SUCCESS", "整单退票成功"},
    {OperationType::Created, "WAITLIST_CREATED", "提交候补"},
    {OperationType::Cancelled, "WAITLIST_CANCELLED", "主动取消候补"},
    {OperationType::Expired, "WAITLIST_EXPIRED", "候补到期"},
    {OperationType::Fulfilled, "WAITLIST_FULFILLED", "候补兑现并出票"},
    {OperationType::Failed, "WAITLIST_FAILED", "行程或报价失效，候补终止"},
    {OperationType::EventProcessed, "INVENTORY_EVENT_PROCESSED", "库存事件处理完成"},
    {OperationType::Change, "ORDER_CHANGED", "整单改签成功"},
    {OperationType::Skipped, "WAITLIST_SKIPPED", "整单暂不可满足，保留原序号"}
};
}

QString OperationLogService::journeyDescription(const Order &order)
{
    if (!order.changeHistory.isEmpty()) {
        const auto &first=order.changeHistory.first();
        return QString("联程购票成功 · %1 段 · %2 人 · %3 分")
            .arg(first.previousLegs.size()).arg(order.ticketCount).arg(first.previousAmount);
    }
    return QString("联程购票成功 · %1 段 · %2 人 · %3 分")
        .arg(order.expectedLegCount).arg(order.ticketCount).arg(order.totalAmount);
}

QString OperationLogService::code(OperationType type)
{
    for (const auto &item : entries) if (item.type == type) return item.code;
    return {};
}
QString OperationLogService::description(OperationType type)
{
    for (const auto &item : entries) if (item.type == type) return item.label;
    return {};
}
std::optional<OperationType> OperationLogService::parse(const QString &value)
{
    for (const auto &item : entries) if (value == item.code) return item.type;
    return {};
}
bool OperationLogService::successful(OperationType type)
{
    return type != OperationType::Failed && type != OperationType::Skipped;
}

void OperationLogService::append(TicketJournal &journal, OperationType type, const QDateTime &time,
                                  qint64 revision, const QString &orderID, const QString &waitID)
{
    journal.logs.append({QUuid::createUuid().toString(QUuid::Id128), type, time, orderID, waitID,
                         description(type), successful(type), revision});
}

QVector<OperationLogRecord> OperationLogService::query(const TicketJournal &journal,
    std::optional<OperationType> type, const QString &keyword, bool newestFirst)
{
    const auto key = keyword.trimmed();
    SinglyLinkedList<OperationLogRecord> matches;
    for (const auto &item : journal.logs) {
        if (type && *type != item.operationType) continue;
        if (key.isEmpty() || key == item.orderID || key == item.waitOrderID)
            matches.pushBack(item);
    }
    matches.mergeSort([newestFirst](const OperationLogRecord &left, const OperationLogRecord &right) {
        if (left.operationTime == right.operationTime)
            return newestFirst ? left.revision > right.revision : left.revision < right.revision;
        return newestFirst ? left.operationTime > right.operationTime : left.operationTime < right.operationTime;
    });
    QVector<OperationLogRecord> result;
    matches.forEach([&](const OperationLogRecord &item) { result.append(item); });
    return result;
}
} // namespace rail
