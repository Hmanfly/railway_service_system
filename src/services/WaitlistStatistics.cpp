// FIFO 跳过是暂时不能整单满足的调度结果。只有兑现记录计入兑现用时。
#include "services/WaitlistStatistics.h"
namespace rail::stats {
namespace {
using Code=ServiceResult::Code;
bool selected(const WaitOrder &w,const StatisticsQuery &q)
{
    if (q.completedWaits && w.status==WaitStatus::WAITING) return false;
    if (!q.allTime() && !includes(q,day(q.completedWaits?w.updatedAt:w.createTime))) return false;
    if ((q.journey==JourneyKind::Direct && w.expectedLegCount!=1)
        || (q.journey==JourneyKind::Transfer && w.expectedLegCount<2)) return false;
    for (int i=0;i<w.requestedLegs.size();++i) {
        if (!q.runID.isEmpty() && q.runID!=w.requestedLegs.at(i).trainRunID) continue;
        if (!q.trainNumber.isEmpty() && q.trainNumber!=w.trainNumbers.value(i)) continue;
        if (!q.seatClass || *q.seatClass==w.preferenceAt(i).seatClass) return true;
    }
    return false;
}
}
ServiceResult waits(const StatisticsSnapshot &s,const StatisticsQuery &q,WaitStats &out)
{
    WaitStats w;
    qint64 elapsed=0,longest=0;
    for (const auto &a:s.waits) {
        if (a.requestedLegs.isEmpty() || a.furtherPreferences.size()+1!=a.requestedLegs.size()
            || a.status<WaitStatus::WAITING || a.status>WaitStatus::FAILED || a.bypassCount<0 || a.attemptCount<a.bypassCount)
            return {Code::InvalidData,"候补记录结构异常"};
        if (!a.createTime.isValid() || (q.completedWaits && a.status!=WaitStatus::WAITING && !a.updatedAt.isValid())) {
            ++w.missingTimes;
            if (!q.allTime()) continue;
        }
        if (!selected(a,q)) continue;
        ++w.total;
        w.multi+=a.requestedLegs.size()>1;
        w.records[int(a.status)].append(a.waitID);
        w.bypassed+=a.bypassCount>0;
        w.maxBypass=qMax(w.maxBypass,a.bypassCount);
        ++w.attemptCounts[a.attemptCount];
        if (!add(w.attempts,a.attemptCount).ok() || !add(w.bypasses,a.bypassCount).ok())
            return {Code::InvalidData,"候补计数溢出"};
        switch (a.status) {
        case WaitStatus::WAITING: {
            ++w.waiting;
            if (!a.createTime.isValid()) break;
            const auto mins=a.createTime.secsTo(s.generatedAt)/60;
            if (a.createTime>s.generatedAt) ++w.missingTimes;
            else ++w.ages[mins<15?0:mins<30?1:mins<60?2:3];
            break;
        }
        case WaitStatus::FULFILLED: {
            ++w.fulfilled;
            w.multiFulfilled+=a.requestedLegs.size()>1;
            if (!a.createTime.isValid() || (q.completedWaits && !a.updatedAt.isValid())) break;
            if (!a.updatedAt.isValid() || a.updatedAt<a.createTime) { ++w.missingTimes; break; }
            auto duration=a.createTime.msecsTo(a.updatedAt);
            if (auto result=add(elapsed,duration); !result.ok()) return result;
            longest=qMax(longest,duration);
            break;
        }
        case WaitStatus::CANCELLED: ++w.cancelled; break;
        case WaitStatus::EXPIRED: ++w.expired; break;
        case WaitStatus::FAILED: ++w.failed; break;
        }
    }
    if (w.total) {
        w.success=double(w.fulfilled)/w.total;
        w.meanAttempts=double(w.attempts)/w.total;
        w.meanBypass=double(w.bypasses)/w.total;
    }
    const auto closed=w.total-w.waiting;
    if (closed) w.closedSuccess=double(w.fulfilled)/closed;
    if (w.fulfilled && !w.missingTimes) {
        w.meanMinutes=double(elapsed)/60000/w.fulfilled;
        w.maxMinutes=double(longest)/60000;
    }
    out=std::move(w);
    return {Code::Success,{}};
}
}
