// 北京时间按自然日切分。所有查询在值快照上执行，不保存跨任务的可变索引。
#include "services/StatisticsService.h"
#include "structures/SinglyLinkedList.h"
#include "services/OrderRules.h"
#include <limits>
#include <QSet>

namespace rail::stats {
using Code=ServiceResult::Code;
QDate day(const QDateTime &time) { return time.toOffsetFromUtc(8*3600).date(); }
QDate bucket(QDate date,GroupBy group)
{
    if (group==GroupBy::Week) return date.addDays(1-date.dayOfWeek());
    if (group==GroupBy::Month) return date.addDays(1-date.day());
    return date;
}
bool includes(const StatisticsQuery &q,QDate date)
{
    return date.isValid() && (q.allTime() || (date>=q.start && date<q.end));
}
QString className(SeatClass type)
{
    return type==SeatClass::Second?"二等座":type==SeatClass::First?"一等座":"商务座";
}
ServiceResult add(qint64 &total,qint64 delta)
{
    using Limit=std::numeric_limits<qint64>;
    if ((delta>0 && total>Limit::max()-delta) || (delta<0 && total<Limit::min()-delta))
        return {Code::InvalidData,"统计累计超出整数范围"};
    total+=delta;
    return {Code::Success,{}};
}

// 日志只证明来源。兑现关系必须唯一，旧单若无来源凭据则保留为未知。
ServiceResult Selection::index(const StatisticsSnapshot &s)
{
    if (!s.generatedAt.isValid() || (!query.allTime() && (!query.start.isValid() || !query.end.isValid() || query.end<=query.start)))
        return {Code::InvalidQuery,"日期范围或统计时钟无效"};
    for (const auto &run:s.runs) {
        if (run.stations.size()<2 || runs.contains(run.runID)) return {Code::InvalidData,"车次定义冲突"};
        runs.insert(run.runID,&run);
    }
    for (const auto &log:s.logs)
        if (log.success && log.operationType==OperationType::Booking) sources.insert(log.orderID,OrderSource::Direct);
    for (const auto &w:s.waits) {
        if (w.status!=WaitStatus::FULFILLED) continue;
        if (w.fulfilledOrderID.isEmpty() || sources.contains(w.fulfilledOrderID))
            return {Code::InvalidData,"候补出票关联冲突"};
        sources.insert(w.fulfilledOrderID,OrderSource::Fulfilled);
    }
    QSet<QString> seen;
    for (const auto &order:s.orders) {
        if (auto check=orders::validate(order); !check.ok()) return check;
        if (seen.contains(order.orderID)) return {Code::DuplicateID,"重复订单"};
        seen.insert(order.orderID);
        if (!sources.contains(order.orderID)) sources.insert(order.orderID,OrderSource::Unknown);
        for (const auto &l:order.legs) {
            const auto *t=runs.value(l.runID);
            if (!t || l.fromIndex<0 || l.toIndex<=l.fromIndex || l.toIndex>=t->stations.size())
                return {Code::InvalidData,"订单引用的车次或区间无效"};
        }
    }
    if (seen.size()!=sources.size()) return {Code::InvalidData,"缺少关联订单"};
    return {Code::Success,{}};
}
bool Selection::leg(const QString &id,SeatClass type) const
{
    const auto *run=runs.value(id);
    return (query.runID.isEmpty() || query.runID==id) && (!query.seatClass || *query.seatClass==type)
        && (query.trainNumber.isEmpty() || (run && run->trainNumber==query.trainNumber));
}
bool Selection::matches(const Order &o) const
{
    if ((query.status && o.status!=*query.status)
        || (query.source!=OrderSource::All && query.source!=sources.value(o.orderID))
        || (query.journey==JourneyKind::Transfer && o.legs.size()==1)
        || (query.journey==JourneyKind::Direct && o.legs.size()!=1)) return false;
    for (const auto &l:o.legs) if (leg(l.runID,l.seatClass)) return true;
    return false;
}
QDate Selection::departure(const Order &o) const
{
    const auto &l=o.legs.first();
    return day(runs.value(l.runID)->stations.at(l.fromIndex).departureTime);
}
bool Selection::event(const Order &o,const QDateTime &time) const
{
    return includes(query,query.basis==DateBasis::Departure?departure(o):day(time));
}
bool Selection::cohort(const Order &o) const { return matches(o) && event(o,o.createTime); }

// 稳定排序只使用严格大于。同分项保留进入链表的先后顺序。
Ranks rank(const Ranks &items,bool ratio)
{
    SinglyLinkedList<Ranking> list;
    for (const auto &item:items) if (!ratio || item.capacity>0) list.pushBack(item);
    list.mergeSort([ratio](const Ranking &a,const Ranking &b) {
        if (ratio) return double(a.value)/a.capacity>double(b.value)/b.capacity;
        return a.value>b.value;
    });
    Ranks result;
    list.forEach([&](const Ranking &row){result.append(row);});
    return result;
}
}
