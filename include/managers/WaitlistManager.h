// 活动队列独占 WAITING 节点，终态只进入历史链。只存业务值，不暴露节点。
#pragma once
#include "common/ServiceResult.h"
#include "models/WaitOrder.h"
#include "structures/LinkedQueue.h"
#include "structures/SinglyLinkedList.h"

namespace rail {
class WaitlistManager final {
public:
    // 按原序号重建，遇重复或倒退时保留旧队列。n 条记录平均 O(n log n)。
    ServiceResult restore(const QVector<WaitOrder> &records, qint64 nextSequence);
    // 新候补只能使用下一个序号。查重 O(n)，尾插 O(1)。
    ServiceResult addWaitOrder(const WaitOrder &order);
    ServiceResult cancelWaitOrder(const QString &id, const QDateTime &now);
    ServiceResult markExpired(const QString &id, const QDateTime &now);
    ServiceResult markFailed(const QString &id, const QDateTime &now, const QString &reason);
    ServiceResult markFulfilled(const QString &id, const QDateTime &now, const QString &orderID);
    ServiceResult recordAttempt(const QString &id, const QDateTime &now, const QString &reason);
    [[nodiscard]] std::optional<WaitOrder> findWaitOrder(const QString &id) const;
    [[nodiscard]] QVector<WaitOrder> findByPhone(const QString &phone) const;
    [[nodiscard]] QVector<WaitOrder> getWaitingOrders() const;
    [[nodiscard]] QVector<WaitOrder> getHistoryOrders() const;
    [[nodiscard]] QVector<WaitOrder> getAllOrders() const;
    [[nodiscard]] int getQueuePosition(const QString &id) const; // 从 1 开始，非活动为 0。
    [[nodiscard]] int getWaitingCount() const { return int(m_waiting.size()); }
    [[nodiscard]] qint64 getNextSequenceNumber() const { return m_next; }

private:
    ServiceResult transition(const QString &id, WaitStatus status, const QDateTime &time,
                             const QString &reason = {}, const QString &orderID = {});
    LinkedQueue<WaitOrder> m_waiting;
    SinglyLinkedList<WaitOrder> m_history;
    qint64 m_next = 1;
};
} // namespace rail
