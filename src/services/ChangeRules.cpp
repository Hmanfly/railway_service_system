// 逐次验证改签链，无需旧时刻表。只有最后一份有效行程参与库存恢复。
#include "services/ChangeRules.h"
#include "services/OrderRules.h"
#include <QSet>
#include <QHash>
namespace rail::changes {
namespace {
bool validJourney(const QVector<OrderLeg> &legs,const QVector<LegSchedule> &times,int count,Money amount)
{
    Money total=0;
    if (times.size()!=legs.size() || !orders::totalPrice(legs,count,total).ok() || amount!=total) return false;
    QSet<QString> used;
    for (qsizetype i=0;i<legs.size();++i) {
        const auto &l=legs.at(i);
        const auto &t=times.at(i);
        if (used.contains(l.runID) || !orders::validIdentifier(l.runID) || l.fromIndex<0 || l.toIndex<=l.fromIndex
            || l.seatClass<SeatClass::Second || l.seatClass>SeatClass::Business || l.seatIDs.size()!=count
            || t.trainNumber.trimmed().isEmpty() || t.fromStation.trimmed().isEmpty() || t.toStation.trimmed().isEmpty()
            || t.fromStation==t.toStation || !t.departureTime.isValid() || !t.arrivalTime.isValid()
            || t.arrivalTime<=t.departureTime) return false;
        if (i && (times.at(i-1).toStation!=t.fromStation || times.at(i-1).arrivalTime>t.departureTime)) return false;
        used.insert(l.runID);
        QSet<QString> seats;
        for (const auto &s:l.seatIDs) {
            if (!orders::validIdentifier(s) || seats.contains(s)) return false;
            seats.insert(s);
        }
    }
    return true;
}

bool same(const QVector<OrderLeg> &left,const QVector<OrderLeg> &right)
{
    if (left.size()!=right.size()) return false;
    for (qsizetype i=0;i<left.size();++i) {
        const auto &a=left.at(i);
        const auto &b=right.at(i);
        if (a.runID!=b.runID || a.fromIndex!=b.fromIndex || a.toIndex!=b.toIndex
            || a.farePerTicket!=b.farePerTicket || a.seatClass!=b.seatClass || a.seatIDs!=b.seatIDs) return false;
    }
    return true;
}
bool connected(const ChangeRecord &a,const ChangeRecord &b)
{
    if (a.newAmount!=b.previousAmount || !same(a.newLegs,b.previousLegs)) return false;
    for (qsizetype i=0;i<a.newSchedule.size();++i) {
        const auto &x=a.newSchedule.at(i);
        const auto &y=b.previousSchedule.at(i);
        if (x.trainNumber!=y.trainNumber || x.fromStation!=y.fromStation || x.toStation!=y.toStation
            || x.departureTime!=y.departureTime || x.arrivalTime!=y.arrivalTime) return false;
    }
    return true;
}
}
// 新行程不重复使用 runID。按物理座位求旧区间减去新区间，交集保留，
// 差集最多为左右两段。同号异车不相交，同车换乘客也不会产生虚假空位。
QVector<ReleasedInterval> released(const ChangeRecord &c)
{
    QHash<QString,const OrderLeg *> runs;
    for (const auto &leg:c.newLegs) runs.insert(leg.runID,&leg);
    QVector<ReleasedInterval> out;
    for (const auto &old:c.previousLegs) {
        const auto *next=runs.value(old.runID);
        QSet<QString> reused;
        if (next) reused=QSet<QString>(next->seatIDs.cbegin(),next->seatIDs.cend());
        QStringList removed,kept;
        for (const auto &s:old.seatIDs) (reused.contains(s)?kept:removed).append(s);
        auto add=[&](int a,int b,const QStringList &ids) {
            if (a<b && !ids.isEmpty()) out.append({old.runID,a,b,old.seatClass,ids});
        };
        add(old.fromIndex,old.toIndex,removed);
        if (!next) continue;
        add(old.fromIndex,qMin(old.toIndex,next->fromIndex),kept);
        add(qMax(old.fromIndex,next->toIndex),old.toIndex,kept);
    }
    return out;
}

bool validHistory(const Order &o)
{
    const ChangeRecord *last=nullptr;
    for (const auto &c:o.changeHistory) {
        if (c.orderID!=o.orderID || !c.changeID.startsWith("CH-") || c.changeID.size()!=35
            || !orders::validIdentifier(c.idempotencyKey) || c.confirmation.size()!=32
            || c.previousRevision<(last?last->committedRevision:1) || c.committedRevision<=1
            || c.committedRevision-1!=c.previousRevision || !c.changeTime.isValid()
            || c.changeTime<(last?last->changeTime:o.createTime) || c.changeTime>o.updatedAt
            || !validJourney(c.previousLegs,c.previousSchedule,o.ticketCount,c.previousAmount)
            || !validJourney(c.newLegs,c.newSchedule,o.ticketCount,c.newAmount)) return false;
        const auto type=c.newAmount==c.previousAmount ? SettlementType::NoDifference
            : c.newAmount>c.previousAmount ? SettlementType::Payment : SettlementType::Refund;
        if (c.settlementStatus!=SettlementStatus::Settled || c.settlementType!=type
            || c.priceDifference!=c.newAmount-c.previousAmount || (last && !connected(*last,c))
            || c.changeTime>=c.previousSchedule.first().departureTime || c.changeTime>=c.newSchedule.first().departureTime)
            return false;
        last=&c;
    }
    return !last || (last->newAmount==o.totalAmount && same(last->newLegs,o.legs)
                     && (!occupiesInventory(o.status) || last->changeTime==o.updatedAt));
}
}
