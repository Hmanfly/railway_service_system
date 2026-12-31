// FIFO 优先的 first-fit。整单可行才在本批临时库存上落座，不满足时原位保留并继续尝试下一笔。
#include "services/WaitlistFulfillmentService.h"
#include "services/BookingTransactionService.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include "services/OperationLogService.h"
#include "managers/SeatAllocator.h"
#include <limits>
#include <QSet>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;
struct Trial {
    BookingRequest request;
    BookingPreview preview;
    QVector<SeatAllocationPlan> plans;
};

// 按提交快照逐段重新核对。即使前一段缺票，也继续检查后续报价，永久失效不能无限留队。
// L 段各查一次车次链并调用一次分配器。试算只读，丢弃 Trial 即放弃本单全部临时方案。
ServiceResult tryAllocate(const WaitOrder &w, const TrainManager &inventory, Trial &trial, WaitAttempt &trace,
                          const SystemSettings &settings)
{
    trial.request = {{}, w.ticketCount, w.passengerNames, w.phoneNumber, "fulfill-" + w.waitID};
    if (w.expectedLegCount - 1 > settings.maxTransfers)
        return {Code::InvalidQuery,"超出当前允许的换乘次数，请重新选择"};
    QSet<QString> used;
    QString shortage;
    for (int i = 0; i < w.expectedLegCount; ++i) {
        const auto &e = w.requestedLegs.at(i);
        // 原报价记录了精确时刻。兑现时再查同站衔接与当前规则，缺票时也继续核对后续段。
        if (used.contains(e.trainRunID)) return {Code::InvalidQuery,"候补路线重复使用运行实例"};
        used.insert(e.trainRunID);
        if (i > 0) {
            const auto &prev = w.requestedLegs.at(i-1);
            if (prev.toStation != e.fromStation || prev.arrivalTime.msecsTo(e.departureTime) < 60000LL * settings.minTransferMinutes)
                return {Code::InvalidQuery,"换乘衔接或最短间隔不再满足要求"};
        }
        const auto &p = w.preferenceAt(i);
        const auto train = inventory.findTrain(e.trainRunID);
        const auto prefix = QString("第 %1 段 %2").arg(i + 1).arg(w.trainNumbers.at(i));
        Money current = 0;
        if (!train || train->trainNumber != w.trainNumbers.at(i)
            || !orders::sumFare(*train, e.fromIndex, e.toIndex, p.seatClass, current).ok() || current != e.fare)
            return {Code::InvalidQuery, prefix + " 车次、席别或报价变更，请重新提交"};
        const auto &from = train->stations.at(e.fromIndex);
        const auto &to = train->stations.at(e.toIndex);
        if (from.stationName != e.fromStation || to.stationName != e.toStation
            || from.departureTime != e.departureTime || to.arrivalTime != e.arrivalTime)
            return {Code::InvalidQuery, prefix + " 站点或时刻已调整，请重新提交"};
        bool offered = false;
        for (const auto &seat : train->seats) {
            if (seat.seatClass == p.seatClass) { offered = true; break; }
        }
        if (!offered) return {Code::InvalidQuery, prefix + " 已无该席别配置，请重新提交"};
        int available = 0;
        auto check = SeatAllocator::countAvailableSeats(*train, e.fromIndex, e.toIndex, p.seatClass, available);
        if (!check.ok()) return check;
        const auto info = prefix + QString("  余 %1 / 需 %2").arg(available).arg(w.ticketCount);
        SeatAllocationPlan plan;
        check = SeatAllocator::allocateSeats(*train, {e.fromIndex, e.toIndex, w.ticketCount, p}, plan);
        if (check.code == Code::InsufficientSeats) {
            shortage = info + "，余票或偏好不满足";
            trace.steps.append(shortage);
            continue;
        }
        if (!check.ok()) return check;
        trace.steps.append(info + "  " + plan.explanation);
        trial.plans.append(plan);
        trial.request.legs.append({e.trainRunID, e.fromIndex, e.toIndex, e.departureTime.date(), p});
        trial.preview.legs.append({e.trainRunID, e.fromIndex, e.toIndex, plan.selectedSeatIDs, e.fare, p.seatClass});
    }
    if (!shortage.isEmpty()) return {Code::InsufficientSeats, shortage};
    return orders::totalPrice(trial.preview.legs, w.ticketCount, trial.preview.totalAmount);
}

// 仅两种预期业务结果可以继续扫描。库存、序号、出票等异常一律中止整个候选事务。
ServiceResult attempt(const WaitOrder &w, TrainManager &inventory, StateData &data, bool demo, WaitAttempt &trace,
                      const SystemSettings &settings)
{
    trace.sequence = w.sequenceNumber;
    trace.people = w.ticketCount;
    trace.waitID = w.waitID;
    Trial trial;
    const auto checked = tryAllocate(w, inventory, trial, trace, settings);
    const auto &now = data.updatedAt;
    if (!checked.ok()) {
        const bool skip = checked.code == Code::InsufficientSeats;
        if (!skip && checked.code != Code::InvalidQuery) return checked;
        trace.result = (skip ? "跳过，保留原序号 · " : "已终止 · ") + checked.message;
        auto changed = skip ? data.waitlist.recordAttempt(w.waitID, now, checked.message)
                            : data.waitlist.markFailed(w.waitID, now, checked.message);
        if (!changed.ok()) return changed;
        OperationLogService::append(data.journal, skip ? OperationType::Skipped : OperationType::Failed,
                                    now, data.revision, {}, w.waitID);
        return {Code::Success, {}};
    }
    if (data.nextOrderSequence == std::numeric_limits<qint64>::max())
        return {Code::InvalidData, "正式订单序号已达上限"};
    Order order;
    auto result = BookingService::makeOrder(trial.request, trial.preview, now, data.nextOrderSequence, demo, order);
    if (!result.ok()) return result;
    // 只有完整的一组方案可以推进批内库存。下一笔看得见本笔占用，外部此时仍看不见。
    result = SeatAllocator::reserveSeats(inventory, trial.plans, order.orderID);
    if (!result.ok()) return result;
    result = data.waitlist.markFulfilled(w.waitID, now, order.orderID);
    if (!result.ok()) return result;
    ++data.nextOrderSequence;
    data.orders.append(order);
    OperationLogService::append(data.journal, OperationType::Fulfilled, now, data.revision, order.orderID, w.waitID);
    trace.orderID = order.orderID;
    trace.result = "已出票 · " + order.orderID;
    return result;
}

ServiceResult scan(const BookingState &disk, StateData &data, bool demo, ScanReport &report,
                   const SystemSettings &settings)
{
    TrainManager inventory;
    for (const auto &train : disk.trains.getAllTrains()) {
        if (auto result = inventory.addTrain(train); !result.ok()) return result;
    }
    // 快照已按全局序号排列。扫描中允许从候选队列摘链，但不会使快照迭代失效。
    for (const auto &w : data.waitlist.getWaitingOrders()) {
        WaitAttempt trace;
        if (auto result = attempt(w, inventory, data, demo, trace, settings); !result.ok()) return result;
        report.attempts.append(trace);
    }
    // 事件只唤醒，不叠加库存。按修订顺序确认本批所有事件，同一快照每人只尝试一次。
    for (const auto &event : data.journal.pending) {
        data.journal.processed.append(event.eventID);
        report.events.append(event.eventID);
        OperationLogService::append(data.journal, OperationType::EventProcessed, data.updatedAt,
                                    data.revision, event.orderID);
    }
    data.journal.pending.clear();
    return {Code::Success, {}};
}
} // namespace

WaitlistFulfillmentService::WaitlistFulfillmentService(BookingState &state, const StateDataStore &store,
                                                       BookingService::Clock clock, SystemSettings settings)
    : m_state(state), m_store(store), m_clock(std::move(clock)), m_settings(std::move(settings)) {}

ServiceResult WaitlistFulfillmentService::process(bool startup, ScanReport &output)
{
    const auto now = m_clock();
    if (!now.isValid()) return {Code::InvalidData, "调度时钟异常"};
    const bool shouldScan = !m_state.journal.pending.isEmpty() || (startup && m_state.waitlist.getWaitingCount());
    bool due = false;
    for (const auto &w : m_state.waitlist.getWaitingOrders())
        if (DeadlineService::isExpired(w, now)) { due = true; break; }
    if (!due && !shouldScan) {
        output = {};
        return {Code::Success, {}};
    }

    ScanReport report;
    auto change = [&](const BookingState &disk, StateData &data) -> ServiceResult {
        data.updatedAt = m_clock(); // 拿到写锁后再取时间，恰好到期也先移入历史。
        report.revision = data.revision;
        auto expired = DeadlineService::expireDueOrders(data.waitlist, data.updatedAt, report.expired);
        if (!expired.ok()) return expired;
        for (const auto &id : report.expired)
            OperationLogService::append(data.journal, OperationType::Expired, data.updatedAt, data.revision, {}, id);
        return shouldScan ? scan(disk, data, m_store.isDemo(), report, m_settings) : expired;
    };
    auto result = BookingTransactionService(m_state, m_store).transact({}, change);
    if (result.ok()) output = std::move(report);
    return result;
}
} // namespace rail
