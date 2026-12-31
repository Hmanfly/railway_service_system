// 清空候选快照，再重放每个有效订单的全部行程。失败时整个候选集合自动销毁。
#include "services/InventoryRecoveryService.h"

#include "managers/SeatAllocator.h"
#include "services/OrderRules.h"
#include <QHash>
#include <QSet>
#include <optional>

namespace rail {
namespace {
using Code = ServiceResult::Code;

} // namespace

ServiceResult InventoryRecoveryService::recover(TrainManager &manager, const QVector<Order> &orders)
{
    auto snapshot = manager.getAllTrains();
    QHash<QString, qsizetype> runs;
    for (qsizetype i = 0; i < snapshot.size(); ++i) {
        auto &train = snapshot[i];
        // 只保留物理定义。Qt 容器写时分离，清空副本不会抹掉当前有效库存。
        for (auto &seat : train.seats)
            seat.occupiedByOrderID.clear();
        if (auto result = SeatAllocator::initializeInventory(train); !result.ok())
            return result;
        runs.insert(train.runID, i);
    }

    QSet<QString> seen, keys, refunds;
    for (const auto &order : orders) {
        const auto prefix = "订单 " + order.orderID + "，";
        if (order.orderID.trimmed().isEmpty())
            return {Code::InvalidID, "订单号不能为空"};
        if (seen.contains(order.orderID))
            return {Code::DuplicateID, prefix + "订单号重复"};
        seen.insert(order.orderID);
        if (auto check = orders::validate(order); !check.ok())
            return {check.code, prefix + check.message};
        if (keys.contains(order.idempotencyKey))
            return {Code::DuplicateRequest, prefix + "幂等请求标识重复"};
        keys.insert(order.idempotencyKey);
        if (order.refund) {
            const auto &record = *order.refund;
            if (refunds.contains(record.refundID))
                return {Code::DuplicateID, prefix + "退票编号重复"};
            if (keys.contains(record.idempotencyKey))
                return {Code::DuplicateRequest, prefix + "退票请求标识与其他交易重复"};
            refunds.insert(record.refundID);
            keys.insert(record.idempotencyKey);
        }

        qsizetype legIndex=0;
        std::optional<StationStop> previous;
        for (const auto &leg : order.legs) {
            const auto context = prefix + "车次 " + leg.runID + "，";
            const auto index = runs.value(leg.runID, -1);
            if (index < 0)
                return {Code::NotFound, context + "运行实例不存在"};
            auto &train = snapshot[index];
            const SeatAllocationPlan plan{leg.runID, leg.fromIndex, leg.toIndex, leg.seatClass,
                                          order.ticketCount, leg.seatIDs, true, "按成交座位恢复"};
            // 已失效订单也要校验引用，但允许其座位已被新订单复用。
            auto status = occupiesInventory(order.status)
                ? SeatAllocator::stage(train, plan, order.orderID, SeatAllocator::Action::Reserve)
                : SeatAllocator::validatePhysicalSeats(train, plan);
            if (!status.ok())
                return {status.code, context + status.message};
            const auto &start = train.stations.at(leg.fromIndex);
            const auto &end = train.stations.at(leg.toIndex);
            // 仅校验最新成交时刻。旧行程只读取历史快照，不要求车次仍存在。
            if (!order.changeHistory.isEmpty()) {
                const auto &t=order.changeHistory.last().newSchedule.at(legIndex++);
                if (t.trainNumber!=train.trainNumber || t.fromStation!=start.stationName || t.toStation!=end.stationName
                    || t.departureTime!=start.departureTime || t.arrivalTime!=end.arrivalTime)
                    return {Code::InvalidData,context+"当前时刻表与最后改签快照不符"};
            }
            if (!start.departureTime.isValid() || !end.arrivalTime.isValid()
                || start.departureTime >= end.arrivalTime)
                return {Code::InvalidData, context + "行程时刻无效"};
            if (!previous && order.refund && order.refund->refundTime >= start.departureTime)
                return {Code::InvalidData, context + "退票时间必须早于首段发车时间"};
            if (previous) {
                const auto link = orders::connectStops(*previous, start);
                if (!link.ok())
                    return {link.code, context + link.message};
            }
            previous = train.stations.at(leg.toIndex);
        }
    }
    return manager.publishInventory(snapshot);
}

} // namespace rail
