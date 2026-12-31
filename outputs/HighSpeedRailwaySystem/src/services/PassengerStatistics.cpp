// 首次遇到的键决定同分排名顺序。整单人数和相关行程段分开累加。
#include "services/PassengerStatistics.h"
#include <QSet>

namespace rail::stats {
namespace {
struct Counter {
    QHash<QString,qsizetype> index;
    Ranks totals;
    void count(const QString &key,qint64 n,QString label={}) {
        if (!index.contains(key)) {
            index.insert(key,totals.size());
            totals.append({label.isEmpty()?key:label,0,0,label.isEmpty()?QString():key});
        }
        totals[index.value(key)].value+=n;
    }
};
}
ServiceResult passengers(const StatisticsSnapshot &s,const Selection &selection,PassengerStats &out)
{
    PassengerStats p;
    Counter trains,active,sections,starts,ends,classes;
    for (const auto &o:s.orders) {
        if (!selection.cohort(o)) continue;
        ++p.orders;
        p.active+=occupiesInventory(o.status);
        p.refunded+=o.status==OrderStatus::REFUNDED;
        p.cancelled+=o.status==OrderStatus::CANCELLED;
        const auto source=selection.sources.value(o.orderID);
        p.directSales+=source==OrderSource::Direct;
        p.fulfilled+=source==OrderSource::Fulfilled;
        p.unknown+=source==OrderSource::Unknown;
        if (auto check=add(p.people,o.ticketCount); !check.ok()) return check;
        if (auto check=add(p.legSeats,qint64(o.ticketCount)*o.legs.size()); !check.ok()) return check;
        const auto &first=o.legs.first();
        const auto &last=o.legs.last();
        starts.count(selection.runs.value(first.runID)->stations.at(first.fromIndex).stationName,o.ticketCount);
        ends.count(selection.runs.value(last.runID)->stations.at(last.toIndex).stationName,o.ticketCount);
        QSet<QString> seen;
        for (const auto &leg:o.legs) {
            if (!selection.leg(leg.runID,leg.seatClass)) continue;
            const auto &run=*selection.runs.value(leg.runID);
            auto label=run.trainNumber+"  "+run.serviceDate.toString("yyyy-MM-dd")+" · "+run.runID;
            trains.count(leg.runID,o.ticketCount,label);
            if (occupiesInventory(o.status) && !seen.contains(leg.runID)) active.count(leg.runID,1,label);
            seen.insert(leg.runID);
            sections.count(run.stations.at(leg.fromIndex).stationName+" → "+run.stations.at(leg.toIndex).stationName,o.ticketCount);
            classes.count(className(leg.seatClass),o.ticketCount);
        }
    }
    p.trains=rank(trains.totals);
    p.activeTrains=rank(active.totals);
    p.sections=rank(sections.totals);
    p.starts=rank(starts.totals);
    p.ends=rank(ends.totals);
    p.classes=rank(classes.totals);
    out=std::move(p);
    return {ServiceResult::Code::Success,{}};
}
}
