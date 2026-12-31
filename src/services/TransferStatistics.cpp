// 整单旅行时间包含换乘。跨午夜用带时区的绝对时刻差，不拼接钟面时间。
#include "services/TransferStatistics.h"
namespace rail::stats {
namespace {
struct Totals {
    JourneyStats result;
    qint64 orders=0,connections=0,changes=0,trip=0,waiting=0;
    Money fares=0;
    bool accept(const QString &id,const QVector<LegSchedule> &times,Money amount)
    {
        const auto n=times.size()-1;
        if (n<0) return false;
        const auto index=qMin<qsizetype>(n,3);
        result.orders[index].append(id);
        ++result.counts[index];
        ++orders;
        if (n) {
            ++connections;
            if (!add(fares,amount).ok() || !add(changes,n).ok()) return false;
        }
        for (int i=0;i<=n;++i) {
            const auto &t=times.at(i);
            if (!t.departureTime.isValid() || !t.arrivalTime.isValid() || t.arrivalTime<=t.departureTime) return false;
            if (i) {
                const auto gap=times.at(i-1).arrivalTime.msecsTo(t.departureTime);
                if (gap<0 || !add(waiting,gap).ok()) return false;
            }
        }
        return add(trip,times.first().departureTime.msecsTo(times.last().arrivalTime)).ok();
    }
    JourneyStats finish() {
        if (orders) {
            result.meanTransfers=double(changes)/orders;
            result.meanMinutes=double(trip)/60000/orders;
        }
        if (changes) result.meanWaitMinutes=double(waiting)/60000/changes;
        if (connections) result.meanFare=fares/connections;
        return result;
    }
};
}
ServiceResult transfers(const StatisticsSnapshot &s,const Selection &selection,PassengerStats &p)
{
    Totals current,original;
    for (const auto &o:s.orders) {
        if (!selection.cohort(o)) continue;
        QVector<LegSchedule> times;
        for (const auto &leg:o.legs) {
            const auto &t=*selection.runs.value(leg.runID);
            auto &from=t.stations.at(leg.fromIndex);
            auto &to=t.stations.at(leg.toIndex);
            times.append({t.trainNumber,from.stationName,to.stationName,from.departureTime,to.arrivalTime});
        }
        const auto *first=o.changeHistory.isEmpty()?nullptr:&o.changeHistory.first();
        if (!current.accept(o.orderID,times,o.totalAmount)
            || !original.accept(o.orderID,first?first->previousSchedule:times,first?first->previousAmount:o.totalAmount))
            return {ServiceResult::Code::InvalidData,"换乘行程时刻异常或合计超出范围"};
    }
    p.current=current.finish();
    p.original=original.finish();
    return {ServiceResult::Code::Success,{}};
}
}
