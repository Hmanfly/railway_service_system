// 序号独立于队列位置。终态按编号摘链，后续候补不出队重排。
#include "managers/WaitlistManager.h"
#include <QSet>
#include <limits>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;
constexpr auto limit = std::numeric_limits<qint64>::max();
}

ServiceResult WaitlistManager::restore(const QVector<WaitOrder> &records, qint64 nextSequence)
{
    if (nextSequence < 1)
        return {Code::InvalidData, "下一候补序号无效"};
    QSet<QString> ids;
    SinglyLinkedList<WaitOrder> sorted;
    for (const auto &item : records) {
        if (item.waitID.trimmed().isEmpty() || ids.contains(item.waitID))
            return {Code::DuplicateID, "候补编号为空或重复"};
        ids.insert(item.waitID);
        sorted.pushBack(item);
    }
    sorted.mergeSort([](const WaitOrder &a, const WaitOrder &b) { return a.sequenceNumber < b.sequenceNumber; });
    WaitlistManager candidate;
    qint64 previous = 0;
    bool valid = true;
    sorted.forEach([&](const WaitOrder &item) {
        if (item.sequenceNumber <= previous || item.sequenceNumber >= nextSequence
            || item.status < WaitStatus::WAITING || item.status > WaitStatus::FAILED)
            valid = false;
        previous = item.sequenceNumber;
        if (item.status == WaitStatus::WAITING) candidate.m_waiting.enqueue(item);
        else candidate.m_history.pushBack(item);
    });
    if (!valid) return {Code::InvalidData, "候补序号重复、越界或状态无效"};
    candidate.m_next = nextSequence;
    *this = std::move(candidate);
    return {Code::Success, {}};
}

ServiceResult WaitlistManager::addWaitOrder(const WaitOrder &order)
{
    if (order.status != WaitStatus::WAITING || order.sequenceNumber != m_next || m_next == limit)
        return {Code::InvalidData, "候补状态或提交序号不合法"};
    if (order.waitID.trimmed().isEmpty() || findWaitOrder(order.waitID))
        return {Code::DuplicateID, "候补编号为空或重复"};
    m_waiting.enqueue(order);
    ++m_next;
    return {Code::Success, {}};
}

// 仅允许从活动节点向终态移动。一次扫描定位，历史尾插后按 ID 删除，O(n)。
ServiceResult WaitlistManager::transition(const QString &id, WaitStatus status, const QDateTime &time,
                                           const QString &reason, const QString &orderID)
{
    auto item = findWaitOrder(id);
    if (!item) return {Code::NotFound, "未找到候补"};
    if (item->status != WaitStatus::WAITING || !time.isValid() || time < item->updatedAt)
        return {Code::InvalidData, "候补已结束或时钟异常"};
    if (status == WaitStatus::FULFILLED || status == WaitStatus::FAILED) {
        if (item->attemptCount == limit) return {Code::InvalidData, "候补尝试计数已满"};
        ++item->attemptCount;
        item->lastAttemptAt = time;
        item->lastFailureReason = reason;
    }
    item->status = status;
    item->updatedAt = time;
    item->fulfilledOrderID = orderID;
    m_history.pushBack(*item);
    m_waiting.removeByID(id, &WaitOrder::waitID);
    return {Code::Success, {}};
}

ServiceResult WaitlistManager::cancelWaitOrder(const QString &id, const QDateTime &now)
{
    return transition(id, WaitStatus::CANCELLED, now);
}

ServiceResult WaitlistManager::markExpired(const QString &id, const QDateTime &now)
{
    return transition(id, WaitStatus::EXPIRED, now);
}

ServiceResult WaitlistManager::markFailed(const QString &id, const QDateTime &now, const QString &reason)
{
    if (reason.isEmpty()) return {Code::InvalidData, "缺少候补失败原因"};
    return transition(id, WaitStatus::FAILED, now, reason);
}

ServiceResult WaitlistManager::markFulfilled(const QString &id, const QDateTime &now, const QString &orderID)
{
    if (orderID.trimmed().isEmpty()) return {Code::InvalidID, "兑现缺少正式订单号"};
    return transition(id, WaitStatus::FULFILLED, now, {}, orderID);
}

// 暂不可满足只在原节点累计尝试和跳过次数。禁止在遍历回调中改动队列结构。
ServiceResult WaitlistManager::recordAttempt(const QString &id, const QDateTime &now, const QString &reason)
{
    ServiceResult result{Code::NotFound, "未找到活动候补"};
    m_waiting.forEach([&](WaitOrder &item) {
        if (item.waitID != id) return;
        result = {Code::InvalidData, "候补尝试时间、原因或次数无效"};
        if (!now.isValid() || now < item.updatedAt || reason.isEmpty()
            || item.attemptCount == limit || item.bypassCount == limit) return;
        ++item.attemptCount;
        ++item.bypassCount;
        item.lastAttemptAt = item.updatedAt = now;
        item.lastFailureReason = reason;
        result = {Code::Success, {}};
    });
    return result;
}

std::optional<WaitOrder> WaitlistManager::findWaitOrder(const QString &id) const
{
    std::optional<WaitOrder> found;
    m_waiting.forEach([&](const WaitOrder &item) { if (item.waitID == id) found = item; });
    if (!found) {
        if (auto *item = m_history.find([&](const WaitOrder &row) { return row.waitID == id; }))
            return *item;
    }
    return found;
}

QVector<WaitOrder> WaitlistManager::getWaitingOrders() const
{
    QVector<WaitOrder> result;
    m_waiting.forEach([&](const WaitOrder &item) { result.append(item); });
    return result;
}

QVector<WaitOrder> WaitlistManager::getHistoryOrders() const
{
    QVector<WaitOrder> result;
    m_history.forEach([&](const WaitOrder &item) { result.append(item); });
    return result;
}

QVector<WaitOrder> WaitlistManager::getAllOrders() const
{
    return getWaitingOrders() + getHistoryOrders();
}

QVector<WaitOrder> WaitlistManager::findByPhone(const QString &phone) const
{
    QVector<WaitOrder> result;
    for (const auto &item : getAllOrders())
        if (item.phoneNumber == phone) result.append(item);
    return result;
}

int WaitlistManager::getQueuePosition(const QString &id) const
{
    int position = 0, index = 0;
    m_waiting.forEach([&](const WaitOrder &item) {
        ++index;
        if (item.waitID == id) position = index;
    });
    return position;
}
} // namespace rail
