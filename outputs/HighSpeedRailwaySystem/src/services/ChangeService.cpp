// 资格检查、临时释放与新票报价。查询、选座和提交都走同一条候选路径。
#include "services/ChangeService.h"
#include "services/DeadlineService.h"
#include "services/OrderRules.h"
#include "managers/SeatAllocator.h"
#include <QUuid>
#include <utility>

namespace rail {
using Code = ServiceResult::Code;
ChangeService::ChangeService(BookingState &state,const StateDataStore &store,const SystemSettings &settings,
                             const ServiceResult &status,BookingService::Clock clock,Listener listener)
    : m_state(state),m_store(store),m_settings(settings),m_status(status),
      m_clock(std::move(clock)),m_listener(std::move(listener)) {}

// 在独立链表上按原订单号验证并整批释放。即使新旧行程有交集，也仅移走本单自己的格子。
ServiceResult ChangeService::candidate(const BookingState &source,const QString &id,const QDateTime &now,
                                        BookingState &trial,ChangePreview &preview) const
{
    if (!m_status.ok()) return m_status;
    const auto original=source.orders.findOrder(id);
    if (!original) return {Code::NotFound,"原订单不存在"};
    if (!occupiesInventory(original->status)) return {Code::InUse,"已退票或已取消，无法改签"};
    if (auto check=orders::validate(*original); !check.ok()) return check;
    if (!now.isValid() || now<original->updatedAt) return {Code::InvalidData,"改签时钟早于订单更新时间"};
    if (auto check=m_store.checkCurrent(source); !check.ok()) return check;
    for (const auto &run:source.trains.getAllTrains())
        if (auto added=trial.trains.addTrain(run); !added.ok()) return added;
    trial.digest=source.digest;
    trial.trainDigest=source.trainDigest;
    trial.revision=source.revision;
    QVector<SeatAllocationPlan> plans;
    for (const auto &leg:original->legs)
        plans.append({leg.runID,leg.fromIndex,leg.toIndex,leg.seatClass,original->ticketCount,leg.seatIDs,true,{}});
    auto released=SeatAllocator::releaseSeats(trial.trains,plans,id);
    if (!released.ok()) return released;
    const auto &first=original->legs.first();
    const auto departure=source.trains.findTrain(first.runID)->stations.at(first.fromIndex).departureTime;
    preview.cutoff=DeadlineService::departureCutoff(departure,m_settings);
    if (!preview.cutoff.isValid() || now>=preview.cutoff)
        return {Code::CutoffPassed,now>=departure?"行程已开始，不能改签":"已过改签截止时间"};
    preview.original=*original;
    return {Code::Success,{}};
}

ServiceResult ChangeService::eligibility(const QString &id,QDateTime &cutoff) const
{
    BookingState trial;
    ChangePreview p;
    auto status=candidate(m_state,id,m_clock(),trial,p);
    cutoff=p.cutoff;
    return status;
}

ServiceResult ChangeService::snapshot(const QString &id,TransferSnapshot &out) const
{
    BookingState trial;
    ChangePreview p;
    const auto now=m_clock();
    if (auto check=candidate(m_state,id,now,trial,p); !check.ok()) return check;
    out={trial.trains.getAllTrains(),m_settings,now,trial.revision};
    return {Code::Success,{}};
}

QVector<ChangeRecord> ChangeService::getChangeHistory(const QString &id) const
{
    const auto order=m_state.orders.findOrder(id);
    return order ? order->changeHistory : QVector<ChangeRecord>{};
}

std::optional<ChangeRecord> ChangeService::findChangeRecord(const QString &id,const QString &changeID) const
{
    for (const auto &entry:getChangeHistory(id)) if (entry.changeID==changeID) return entry;
    return {};
}
} // namespace rail
