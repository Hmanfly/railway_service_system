// 预览只返回完整报价，原订单、库存和序号均不变。
#include "services/ChangeService.h"
#include "services/JourneyRequest.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QIODevice>
#include <QUuid>

namespace rail {
namespace {
// 调用前已由原座位归属校验和购票分配校验确认所有区间存在。
QVector<LegSchedule> schedule(const TrainManager &trains,const QVector<OrderLeg> &legs)
{
    QVector<LegSchedule> rows;
    for (const auto &leg:legs) {
        const auto run=trains.findTrain(leg.runID);
        const auto &from=run->stations.at(leg.fromIndex);
        const auto &to=run->stations.at(leg.toIndex);
        rows.append({run->trainNumber,from.stationName,to.stationName,from.departureTime,to.arrivalTime});
    }
    return rows;
}
}

// 同时绑定请求与实际分配结果。请求相同但座位重新分配，也必须重新确认。
QByteArray ChangeService::digest(const ChangeRequest &request,const ChangePreview &p)
{
    QByteArray bytes;
    QDataStream out(&bytes,QIODevice::WriteOnly);
    const auto &c=p.proposal;
    if (request.allowEndpointChange) out << QStringLiteral("new-endpoints");
    out << journey::fingerprint(request.replacement,{}) << request.orderID << c.orderID << c.changeID
        << c.idempotencyKey << c.previousRevision << c.previousAmount << c.newAmount << c.priceDifference
        << int(c.settlementType) << p.cutoff << p.availableSeats << p.original.passengerNames;
    if (request.replacement.selection) {
        const auto &route=*request.replacement.selection;
        out << route.groupFare << route.itinerary.totalFare << route.trainNumbers << int(route.seatClass)
            << route.passengerCount;
        for (const auto &l:route.itinerary.legs)
            out << l.trainRunID << l.fromIndex << l.toIndex << l.fromStation << l.toStation
                << l.departureTime << l.arrivalTime << l.fare;
    }
    auto write=[&](const QVector<OrderLeg> &legs,const QVector<LegSchedule> &times) {
        out << qint64(legs.size()) << qint64(times.size());
        for (const auto &leg:legs)
            out << leg.runID << leg.fromIndex << leg.toIndex << leg.seatIDs << leg.farePerTicket << int(leg.seatClass);
        for (const auto &t:times)
            out << t.trainNumber << t.fromStation << t.toStation << t.departureTime << t.arrivalTime;
    };
    write(c.previousLegs,c.previousSchedule);
    write(c.newLegs,c.newSchedule);
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}

ServiceResult ChangeService::build(const BookingState &source,const ChangeRequest &r,const QDateTime &now,
                                   const QString &id,ChangePreview &out) const
{
    using Code=ServiceResult::Code;
    BookingState trial;
    ChangePreview p;
    if (auto check=candidate(source,r.orderID,now,trial,p); !check.ok()) return check;
    if (auto plan=allocateNewJourney(trial,r.replacement,now,p); !plan.ok()) return plan;
    auto &c=p.proposal;
    c.orderID=r.orderID;
    c.changeID=id;
    c.idempotencyKey=r.replacement.idempotencyKey;
    c.previousRevision=source.revision;
    c.previousLegs=p.original.legs;
    c.previousAmount=p.original.totalAmount;
    c.previousSchedule=schedule(trial.trains,c.previousLegs);
    c.newSchedule=schedule(trial.trains,c.newLegs);
    if (!r.allowEndpointChange && (c.previousSchedule.first().fromStation!=c.newSchedule.first().fromStation
        || c.previousSchedule.last().toStation!=c.newSchedule.last().toStation))
        return {Code::InvalidQuery,"整单改签不能改变起点和终点"};
    SettlementResult price;
    if (auto result=calculatePriceDifference(c.previousAmount,c.newAmount,price); !result.ok()) return result;
    c.priceDifference=price.difference;
    c.settlementType=price.type;
    c.confirmation=digest(r,p);
    out=std::move(p);
    return {Code::Success,{}};
}

ServiceResult ChangeService::previewChange(const ChangeRequest &r,ChangePreview &p) const
{
    return build(m_state,r,m_clock(),"CH-"+QUuid::createUuid().toString(QUuid::Id128),p);
}
} // namespace rail
