// 候补、事件、日志的跨记录约束。在锁内恢复与提交两条路径共用，不从当前余票推断历史。
#include "ActivityJson.h"
#include "JsonFile.h"
#include "services/ChangeRules.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include "services/OperationLogService.h"
#include <QHash>
#include <QSet>

namespace rail::json {
namespace {
using Code = ServiceResult::Code;
using Index = QHash<QString, const Order *>;

bool validTime(const QDateTime &t)
{
    QDateTime parsed;
    return t.isValid() && parseTime(encodeTime(t), parsed) && parsed == t;
}

// 只校验提交时的快照。现在的车次可能已调整，启动扫描应能把失效申请移入失败历史。
bool validWait(const WaitOrder &w, const QDateTime &updated)
{
    if (!orders::validIdentifier(w.waitID)
        || !orders::passengers(w.phoneNumber, w.passengerNames, w.ticketCount, w.idempotencyKey).ok()
        || w.requestedLegs.isEmpty() || w.requestedLegs.size() != w.expectedLegCount
        || w.trainNumbers.size() != w.expectedLegCount || w.furtherPreferences.size() != w.expectedLegCount - 1
        || !validTime(w.createTime) || !validTime(w.updatedAt) || w.updatedAt < w.createTime || w.updatedAt > updated)
        return false;
    SystemSettings rules;
    rules.maxWaitMinutes = w.maxWaitMinutes;
    rules.departureCutoffMinutes = w.departureCutoffMinutes;
    QDateTime deadline;
    if (!DeadlineService::calculateDeadline(w.createTime, w.requestedLegs.first().departureTime, rules, deadline).ok()
        || deadline != w.deadline || !validTime(w.deadline)
        || (w.status == WaitStatus::EXPIRED) != (w.updatedAt >= w.deadline)) return false;
    const bool finalAttempt = w.status == WaitStatus::FULFILLED || w.status == WaitStatus::FAILED;
    if (w.bypassCount < 0 || w.attemptCount < w.bypassCount || w.attemptCount - w.bypassCount != int(finalAttempt)
        || (w.attemptCount > 0) != w.lastAttemptAt.isValid()
        || (w.lastAttemptAt.isValid() && (!validTime(w.lastAttemptAt) || w.lastAttemptAt < w.createTime
            || w.lastAttemptAt > w.updatedAt || w.lastAttemptAt >= w.deadline))
        || (finalAttempt && w.lastAttemptAt != w.updatedAt)
        || (w.status == WaitStatus::FULFILLED) != !w.fulfilledOrderID.isEmpty()
        || ((w.attemptCount > 0 && w.status != WaitStatus::FULFILLED) != !w.lastFailureReason.isEmpty())) return false;
    QVector<OrderLeg> prices;
    for (int i = 0; i < w.expectedLegCount; ++i) {
        const auto &e = w.requestedLegs.at(i);
        const auto &p = w.preferenceAt(i);
        if (w.trainNumbers.at(i).trimmed().isEmpty() || !orders::validIdentifier(e.trainRunID) || e.fromIndex < 0 || e.toIndex <= e.fromIndex
            || e.fromStation.trimmed().isEmpty() || e.toStation.trimmed().isEmpty()
            || !validTime(e.departureTime) || !validTime(e.arrivalTime) || e.arrivalTime <= e.departureTime
            || p.seatClass < SeatClass::Second || p.seatClass > SeatClass::Business
            || (p.seatPosition && (*p.seatPosition < SeatPosition::Window || *p.seatPosition > SeatPosition::Middle))
            || p.preferredCarriage.value_or(1) < 1) return false;
        if (i > 0) {
            const auto &prev = w.requestedLegs.at(i - 1);
            if (!orders::connectStops({prev.toStation, prev.arrivalTime, {}},
                                      {e.fromStation, {}, e.departureTime}).ok()) return false;
        }
        prices.append({e.trainRunID, e.fromIndex, e.toIndex, {}, e.fare, p.seatClass});
    }
    Money total = 0;
    return orders::totalPrice(prices, w.ticketCount, total).ok();
}

// 候补兑现与原购票日志指向首次出票，后续改签不得改写该成交事实。
const QVector<OrderLeg> &issued(const Order &o)
{
    return o.changeHistory.isEmpty()?o.legs:o.changeHistory.first().previousLegs;
}

bool matches(const WaitOrder &w, const Order *order)
{
    if (!order || order->passengerNames != w.passengerNames || order->phoneNumber != w.phoneNumber
        || order->createTime != w.updatedAt || issued(*order).size() != w.expectedLegCount
        || order->idempotencyKey != "fulfill-" + w.waitID) return false;
    for (int i = 0; i < w.expectedLegCount; ++i) {
        const auto &leg = issued(*order).at(i);
        const auto &edge = w.requestedLegs.at(i);
        if (leg.runID != edge.trainRunID || leg.fromIndex != edge.fromIndex || leg.toIndex != edge.toIndex
            || leg.seatClass != w.preferenceAt(i).seatClass || leg.farePerTicket != edge.fare) return false;
    }
    return true;
}

bool matches(const InventoryChangeEvent &event, const Order *order)
{
    if (order && event.type==InventoryChangeEvent::Type::JourneyChange) {
        for (const auto &c:order->changeHistory) {
            if (event.eventID!=c.changeID) continue;
            auto parts=changes::released(c);
            if (event.revision!=c.committedRevision || event.committedAt!=c.changeTime
                || parts.isEmpty() || parts.size()!=event.intervals.size()) return false;
            for (qsizetype i=0;i<parts.size();++i) {
                const auto &a=parts.at(i);
                const auto &b=event.intervals.at(i);
                if (a.runID!=b.runID || a.fromIndex!=b.fromIndex || a.toIndex!=b.toIndex
                    || a.seatClass!=b.seatClass || a.seatIDs!=b.seatIDs) return false;
            }
            return true;
        }
        return false;
    }
    if (!order || !order->refund || event.eventID != order->refund->refundID
        || event.committedAt != order->refund->refundTime || event.intervals.size() != order->legs.size()) return false;
    for (qsizetype i = 0; i < event.intervals.size(); ++i) {
        const auto &part = event.intervals.at(i);
        const auto &leg = order->legs.at(i);
        if (leg.runID != part.runID || leg.fromIndex != part.fromIndex || leg.toIndex != part.toIndex
            || leg.seatClass != part.seatClass || leg.seatIDs != part.seatIDs) return false;
    }
    return true;
}
// 日志的关联和结果必须与业务一致。例如仅有退款凭证并不能证明事件已经消费。
bool logMatches(const OperationLogRecord &log, const Index &index, const QHash<QString, WaitOrder> &waits,
                const QSet<QString> &processed)
{
    const auto type = log.operationType;
    const auto *order = index.value(log.orderID);
    if (type==OperationType::Change) {
        if (!order || !log.waitOrderID.isEmpty()) return false;
        for (const auto &c:order->changeHistory)
            if (c.committedRevision==log.revision && c.changeTime==log.operationTime) return true;
        return false;
    }
    if (type == OperationType::Booking)
        return order && log.waitOrderID.isEmpty() && order->createTime == log.operationTime;
    if (type==OperationType::EventProcessed && order && log.waitOrderID.isEmpty()) {
        for (const auto &c:order->changeHistory)
            if (processed.contains(c.changeID) && log.operationTime>=c.changeTime && log.revision>c.committedRevision)
                return true;
    }
    if (type == OperationType::Refund || type == OperationType::EventProcessed) {
        if (!order || !order->refund || !log.waitOrderID.isEmpty()) return false;
        if (type == OperationType::Refund) return order->refund->refundTime == log.operationTime;
        return processed.contains(order->refund->refundID) && log.operationTime >= order->refund->refundTime;
    }
    auto it = waits.constFind(log.waitOrderID);
    if (it == waits.cend()) return false;
    const auto &w = it.value();
    if (type == OperationType::Fulfilled)
        return order && w.fulfilledOrderID == order->orderID && w.updatedAt == log.operationTime;
    if (!log.orderID.isEmpty()) return false;
    if (type == OperationType::Created) return w.createTime == log.operationTime;
    if (type == OperationType::Skipped)
        return w.bypassCount > 0 && log.operationTime >= w.createTime && log.operationTime <= w.lastAttemptAt;
    return log.operationTime == w.updatedAt && ((type == OperationType::Failed && w.status == WaitStatus::FAILED)
        || (type == OperationType::Cancelled && w.status == WaitStatus::CANCELLED)
        || (type == OperationType::Expired && w.status == WaitStatus::EXPIRED));
}
} // namespace

// 以临时散列表检查引用、去重。期望时间和辅助空间均与业务记录和行程总量线性相关。
ServiceResult validateActivity(const StateData &data)
{
    Index index;
    QSet<QString> keys, receipts, seen, logs;
    QHash<QString, WaitOrder> waits;
    for (const auto &order : data.orders) {
        index.insert(order.orderID, &order);
        keys.insert(order.idempotencyKey);
        if (order.refund) {
            keys.insert(order.refund->idempotencyKey);
            receipts.insert(order.refund->refundID);
        }
    }
    QSet<QString> ids, releases, changeKeys;
    QSet<qint64> revisions;
    for (const auto &o:data.orders) {
        for (const auto &c:o.changeHistory) {
            if (ids.contains(c.changeID) || receipts.contains(c.changeID) || keys.contains(c.idempotencyKey)
                || c.committedRevision>data.revision || revisions.contains(c.committedRevision))
                return {Code::InvalidData,"改签编号、请求或版本冲突"};
            ids.insert(c.changeID);
            if (!changes::released(c).isEmpty()) {
                receipts.insert(c.changeID);
                releases.insert(c.changeID);
            }
            keys.insert(c.idempotencyKey);
            changeKeys.insert(c.idempotencyKey);
            revisions.insert(c.committedRevision);
        }
    }
    for (const auto &w : data.waitlist.getAllOrders()) {
        if (changeKeys.contains("fulfill-"+w.waitID))
            return {Code::DuplicateRequest,"自动出票请求冲突"};
        if (!validWait(w, data.updatedAt) || keys.contains(w.idempotencyKey))
            return {Code::InvalidData, "候补行程、人数、标识或期限无效"};
        keys.insert(w.idempotencyKey);
        waits.insert(w.waitID, w);
        if (w.status == WaitStatus::FULFILLED && !matches(w, index.value(w.fulfilledOrderID)))
            return {Code::InvalidData, "候补与正式订单关联错误"};
    }
    for (const auto &id : data.journal.processed) {
        if (!receipts.contains(id) || seen.contains(id)) return {Code::InvalidData, "已处理事件无效或重复"};
        seen.insert(id);
    }
    const auto processed = seen;
    qint64 previous = 0;
    for (const auto &event : data.journal.pending) {
        if (event.revision <= previous || event.revision > data.revision || seen.contains(event.eventID)
            || !matches(event, index.value(event.orderID))) return {Code::InvalidData, "事件重复或与退票、改签凭证不符"};
        previous = event.revision;
        seen.insert(event.eventID);
    }
    if (!releases.subtract(seen).isEmpty()) return {Code::InvalidData,"缺少改签释放事件"};
    previous = 1;
    for (const auto &log : data.journal.logs) {
        const auto type = log.operationType;
        // 旧 v3 的固定说明仍可读。新联程摘要必须能从同一订单逐字重算。
        const auto *ticket = index.value(log.orderID);
        const bool journey = type == OperationType::Booking && ticket && issued(*ticket).size() > 1
            && log.description == OperationLogService::journeyDescription(*ticket);
        if (!orders::validIdentifier(log.logID) || logs.contains(log.logID) || log.revision < previous
            || log.revision > data.revision || !validTime(log.operationTime) || log.operationTime > data.updatedAt
            || !logMatches(log, index, waits, processed)
            || (!journey && log.description != OperationLogService::description(type)) || log.success != OperationLogService::successful(type))
            return {Code::InvalidData, "操作日志版本、编号、内容或关联无效"};
        if (type==OperationType::Change && !revisions.remove(log.revision)) return {Code::InvalidData,"改签日志重复"};
        previous = log.revision;
        logs.insert(log.logID);
    }
    if (!revisions.isEmpty()) return {Code::InvalidData,"缺少改签日志"};
    return {Code::Success, {}};
}
} // namespace rail::json
