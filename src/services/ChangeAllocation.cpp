// 改签搜索和分配使用同一口径的候选库存，复用购票的偏好、手选和多段临时占用。
#include "services/ChangeService.h"
#include "managers/SeatAllocator.h"
#include "services/TrainSearchService.h"

namespace rail {
using Code = ServiceResult::Code;
ServiceResult ChangeService::seatView(const QString &id,const BookingLeg &leg,SeatInventoryView &view,
                                      SeatAllocationPlan &plan) const
{
    BookingState trial;
    ChangePreview p;
    if (auto check=candidate(m_state,id,m_clock(),trial,p); !check.ok()) return check;
    const auto train=trial.trains.findTrain(leg.runID);
    if (!train) return {Code::NotFound,"目标车次不存在"};
    auto inspect=SeatAllocator::inspect(*train,leg.fromIndex,leg.toIndex,leg.preference.seatClass,view);
    if (!inspect.ok()) return inspect;
    return BookingService(trial,m_store,m_settings,m_status,m_clock).previewSeats(leg,p.original.ticketCount,plan);
}

// 原票已在 trial 中整体释放。不同车次相同座位编号彼此独立，整套方案必须一次通过。
ServiceResult ChangeService::allocateNewJourney(BookingState &trial,const BookingRequest &request,
                                                const QDateTime &now,ChangePreview &p) const
{
    const auto &old=p.original;
    if (request.phoneNumber!=old.phoneNumber || request.passengerCount!=old.ticketCount
        || request.passengerNames!=old.passengerNames)
        return {Code::InvalidQuery,"改签必须保留原联系手机、全部乘客及顺序"};
    BookingPreview quote;
    BookingService service(trial,m_store,m_settings,m_status,m_clock);
    if (auto result=service.plan(trial,request,now,quote); !result.ok()) return result;
    for (const auto &leg:quote.legs) {
        const auto run=trial.trains.findTrain(leg.runID);
        int seats=0;
        if (quote.legs.size()==1) {
            // 直达沿用查询服务在候选库存上的人数、上车日和余票口径，只核对选中实例。
            TrainManager selected;
            if (auto check=selected.addTrain(*run); !check.ok()) return check;
            const TrainSearchQuery q{run->stations.at(leg.fromIndex).stationName,run->stations.at(leg.toIndex).stationName,
                                     request.legs.first().boardingDate,leg.seatClass,old.ticketCount};
            QVector<TrainSearchResult> found;
            auto result=TrainSearchService(selected).searchDirectTrains(q,found);
            if (!result.ok()) return result;
            if (found.isEmpty() || found.first().totalFare!=leg.farePerTicket)
                return {Code::StaleState,"直达区间或报价已失效"};
            seats=found.first().availableSeatCount;
        } else {
            auto status=SeatAllocator::countAvailableSeats(*run,leg.fromIndex,leg.toIndex,leg.seatClass,seats);
            if (!status.ok()) return status;
        }
        p.availableSeats.append(seats);
    }
    p.proposal.newLegs=quote.legs;
    p.proposal.newAmount=quote.totalAmount;
    return {Code::Success,{}};
}
} // namespace rail
