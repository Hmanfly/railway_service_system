// 用同一份候选变更分别做只读预览和锁内正式退票。回执和事件只能来自已落盘的订单。
#include "services/RefundService.h"
#include "services/OperationLogService.h"
#include "services/BookingTransactionService.h"
#include "services/OrderRules.h"
#include "managers/SeatAllocator.h"
#include <QUuid>
#include <utility>
#include <limits>

namespace rail {
namespace {
using Code = ServiceResult::Code;

ServiceResult identify(const RefundRequest &request, const Order &order)
{
    if (order.orderID != request.orderID)
        return {Code::DuplicateRequest, "退票请求标识已用于其他订单"};
    if (order.phoneNumber != request.phoneNumber)
        return {Code::InvalidData, "联系手机号与订单不符，请重新核验"};
    return {Code::Success, {}};
}

// 退款按原成交金额，绝不按现价计算。全单只检查首段实际乘车站，不能用始发站代替。
ServiceResult eligibility(const BookingState &state, const Order &order, const QDateTime &now)
{
    if (!occupiesInventory(order.status) || order.refund)
        return {Code::InvalidData, order.status == OrderStatus::CANCELLED
            ? "该订单已取消，无法退票" : "该订单已退票，不能重复退票"};
    if (auto check = orders::validate(order); !check.ok())
        return check;
    const auto &first = order.legs.first();
    const auto run = state.trains.findTrain(first.runID);
    if (!run || first.fromIndex < 0 || first.fromIndex >= run->stations.size())
        return {Code::InvalidData, "首段车次或上车站无效"};
    const auto departure = run->stations.at(first.fromIndex).departureTime;
    if (!now.isValid() || !departure.isValid() || now < order.updatedAt)
        return {Code::InvalidData, "退票时钟异常，请核对系统时间"};
    if (now >= departure)
        return {Code::CutoffPassed, "首段行程已发车，无法整单退票"};
    return {Code::Success, {}};
}

// 输入为已验证的状态及独立订单副本。仅在副本原位置更新状态，原票号、乘客、
// 行程和成交价完整保留，退票不占用下一个购票序号。
ServiceResult propose(const BookingState &state, const RefundRequest &request, const QDateTime &now,
                      StateData &next, Order &changed)
{
    if (!orders::validIdentifier(request.orderID) || !orders::validIdentifier(request.idempotencyKey))
        return {Code::InvalidID, "订单号或退票请求标识无效"};
    for (auto &order : next.orders) {
        if (order.orderID != request.orderID)
            continue;
        if (auto check = identify(request, order); !check.ok())
            return check;
        if (auto check = eligibility(state, order, now); !check.ok())
            return check;
        const auto id = "RF-" + QUuid::createUuid().toString(QUuid::Id128).toUpper();
        order.refund = RefundRecord{id, order.orderID, now, order.totalAmount,
                                    order.ticketCount, request.idempotencyKey};
        order.status = OrderStatus::REFUNDED;
        order.updatedAt = next.updatedAt = now;
        changed = order;
        return {Code::Success, {}};
    }
    return {Code::NotFound, "没有找到该订单"};
}

InventoryChangeEvent releaseEvent(const Order &order, qint64 revision)
{
    InventoryChangeEvent event;
    event.eventID = order.refund->refundID;
    event.orderID = order.orderID;
    event.revision = revision;
    event.committedAt = order.updatedAt;
    for (const auto &leg : order.legs)
        event.intervals.append({leg.runID, leg.fromIndex, leg.toIndex, leg.seatClass, leg.seatIDs});
    return event;
}
} // namespace

RefundService::RefundService(BookingState &state, const StateDataStore &store, const ServiceResult &status,
                             Clock clock, Listener listener)
    : m_state(state), m_store(store), m_status(status), m_clock(std::move(clock)),
      m_listener(std::move(listener)) {}

// 候选库存由有效订单全量重放。独立对原库存副本按成交座位调用统一的逐格所有权校验，
// 要求两者全表相等，从而同时保护其他订单、相邻区间和其他席别。绝不在正式链上释放。
ServiceResult RefundService::verifyRelease(const BookingState &before, const BookingState &after,
                                            const Order &order)
{
    TrainManager expected;
    for (const auto &run : before.trains.getAllTrains()) {
        if (auto result = expected.addTrain(run); !result.ok())
            return result;
    }
    QVector<SeatAllocationPlan> plans;
    for (const auto &leg : order.legs)
        plans.append({leg.runID, leg.fromIndex, leg.toIndex, leg.seatClass,
                      order.ticketCount, leg.seatIDs, true, "核对整单释放范围"});
    if (auto check = SeatAllocator::releaseSeats(expected, plans, order.orderID); !check.ok())
        return check;
    if (!BookingTransactionService::sameInventory(expected, after.trains))
        return {Code::SeatConflict, "订单与区间占用不一致，请重新加载"};
    return {Code::Success, {}};
}

ServiceResult RefundService::simulate(const RefundRequest &request, RefundPreview &preview) const
{
    if (!m_status.ok())
        return m_status;
    if (auto check = m_store.checkCurrent(m_state); !check.ok())
        return check;
    if (m_state.revision == std::numeric_limits<qint64>::max())
        return {Code::InvalidData, "版本已达上限"};
    const auto original = m_state.orders.findOrder(request.orderID);
    StateData next;
    if (auto status = m_state.nextState(next); !status.ok()) return status;
    Order changed;
    const auto now = m_clock();
    if (auto result = propose(m_state, request, now, next, changed); !result.ok())
        return result;
    BookingState candidate;
    if (auto check = StateDataStore::prepare(m_state.trains.getAllTrains(), next, candidate); !check.ok())
        return check;
    if (auto check = verifyRelease(m_state, candidate, changed); !check.ok())
        return check;

    const auto &first = changed.legs.first();
    const auto run = m_state.trains.findTrain(first.runID);
    preview.msecsUntilDeparture = now.msecsTo(run->stations.at(first.fromIndex).departureTime);
    preview.original = *original;
    preview.refundAmount = changed.refund->refundAmount;
    preview.confirmation = {m_state.revision, m_state.digest, m_state.trainDigest,
                            request.orderID, request.idempotencyKey};
    for (const auto &leg : changed.legs) {
        RefundImpact impact;
        const auto inspect = [&](const BookingState &state, SeatInventoryView &view) {
            const auto run = state.trains.findTrain(leg.runID); // 已通过两份全量校验。
            return SeatAllocator::inspect(*run, leg.fromIndex, leg.toIndex, leg.seatClass, view);
        };
        if (auto result = inspect(m_state, impact.before); !result.ok())
            return result;
        if (auto result = inspect(candidate, impact.after); !result.ok())
            return result;
        preview.releasedCells += qint64(leg.toIndex - leg.fromIndex) * changed.ticketCount;
        preview.impacts.append(std::move(impact));
    }
    preview.eligible = true;
    return {Code::Success, {}};
}

ServiceResult RefundService::previewRefund(const RefundRequest &request, RefundPreview &output) const
{
    RefundPreview preview;
    const auto check = simulate(request, preview);
    output = check.ok() ? std::move(preview) : RefundPreview{};
    output.reason = check.message;
    return check;
}

ServiceResult RefundService::validateRefundRequest(const RefundRequest &request) const
{
    RefundPreview preview;
    return previewRefund(request, preview);
}

ServiceResult RefundService::refundOrder(const RefundRequest &request, RefundResult &output,
                                         const RefundConfirmation *confirmed)
{
    output = {};
    Order changed;
    bool duplicate = false;
    auto replay = [&](const Order &saved) -> ServiceResult {
        if (auto check = identify(request, saved); !check.ok())
            return check;
        changed = saved;
        duplicate = true;
        return {Code::Success, {}};
    };
    auto change = [&](const BookingState &disk, StateData &next) -> ServiceResult {
        if (confirmed && (confirmed->revision != disk.revision || confirmed->digest != disk.digest
            || confirmed->trainDigest != disk.trainDigest || confirmed->orderID != request.orderID
            || confirmed->requestKey != request.idempotencyKey))
            return {Code::StaleState, "退票预览已过期或请求已变化，请重新核验"};
        auto result = propose(disk, request, m_clock(), next, changed);
        if (!result.ok()) return result;
        // 发件箱事件与退票、日志共享同一提交点。内存通知丢失时可从磁盘继续。
        next.journal.pending.append(releaseEvent(changed, next.revision));
        OperationLogService::append(next.journal, OperationType::Refund, next.updatedAt, next.revision, changed.orderID);
        return result;
    };
    auto verify = [&](const BookingState &before, const BookingState &after) {
        return verifyRelease(before, after, changed);
    };
    BookingTransactionService transaction(m_state, m_store);
    auto result = m_status.ok() ? transaction.transact(request.idempotencyKey, change, replay, verify) : m_status;
    if (!result.ok()) {
        output.message = result.message;
        return result;
    }
    result.message = duplicate ? "该请求已完成，已取回原退票凭证" : "整单退票成功，已释放全部行程的座位";
    output = {true, duplicate, *changed.refund, changed.status, result.message};
    // transact 已完成原子提交、内存交换并释放锁。通知是唤醒信号，失败时不能再撤销交易。
    if (!duplicate && m_listener) {
        try {
            m_listener(releaseEvent(changed, m_state.revision));
        } catch (...) {
            result.message += "。库存通知未送达，请重新扫描库存";
            output.message = result.message;
        }
    }
    return result;
}

std::optional<RefundRecord> RefundService::findRefundRecord(const QString &orderID, const QString &phone) const
{
    if (!m_status.ok() || !m_store.checkCurrent(m_state).ok())
        return {};
    const auto order = m_state.orders.findOrder(orderID);
    return order && order->phoneNumber == phone ? order->refund : std::nullopt;
}
} // namespace rail
