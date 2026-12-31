// 以记录为计数单位。一次改签两侧重复出现的运行实例只增加一次引用。
#include "services/TrainAdminTypes.h"
#include <QSet>

namespace rail {
bool TrainReferenceReport::canDelete() const
{
    return !(activeOrderCount || historicalOrderCount || waitingWaitOrderCount || historicalWaitOrderCount
             || changeHistoryReferenceCount || pendingInventoryEventCount);
}
QString TrainReferenceReport::reason() const
{
    if (canDelete()) return "无业务引用，可编辑或删除";
    return QString("已锁定，请复制为新计划。有效订单 %1，历史订单 %2，等待候补 %3，历史候补 %4，改签 %5，待处理事件 %6")
        .arg(activeOrderCount).arg(historicalOrderCount).arg(waitingWaitOrderCount)
        .arg(historicalWaitOrderCount).arg(changeHistoryReferenceCount).arg(pendingInventoryEventCount);
}

bool AdminFilter::matches(const Train &t) const
{
    return !t.stations.isEmpty() && t.runID.contains(id,Qt::CaseInsensitive)
        && t.trainNumber.contains(number,Qt::CaseInsensitive) && (!day.isValid() || t.serviceDate==day)
        && t.stations.first().stationName.contains(origin) && t.stations.last().stationName.contains(destination);
}

// 只遍历一次每组链和记录。平均时间与引用段数成正比，空间与不同 runID 数成正比。
ReferenceIndex trainReferences(const BookingState &state)
{
    ReferenceIndex index;
    for (const auto &order:state.orders.getAllOrders()) {
        QSet<QString> runs;
        for (const auto &leg:order.legs) runs.insert(leg.runID);
        for (const auto &id:runs) {
            auto &ref=index[id];
            if (occupiesInventory(order.status)) ++ref.activeOrderCount;
            else ++ref.historicalOrderCount;
        }
        for (const auto &change:order.changeHistory) {
            runs.clear();
            for (const auto &leg:change.previousLegs) runs.insert(leg.runID);
            for (const auto &leg:change.newLegs) runs.insert(leg.runID);
            for (const auto &id:runs) ++index[id].changeHistoryReferenceCount;
        }
    }
    for (const auto &wait:state.waitlist.getAllOrders()) {
        QSet<QString> runs;
        for (const auto &leg:wait.requestedLegs) runs.insert(leg.trainRunID);
        for (const auto &id:runs) {
            auto &ref=index[id];
            if (wait.status==WaitStatus::WAITING) ++ref.waitingWaitOrderCount;
            else ++ref.historicalWaitOrderCount;
        }
    }
    for (const auto &event:state.journal.pending) {
        QSet<QString> runs;
        for (const auto &part:event.intervals) runs.insert(part.runID);
        for (const auto &id:runs) ++index[id].pendingInventoryEventCount;
    }
    return index;
}
}
