// 将一个精确运行区间转换成单段行程，与联程共用手选座位、订单预览及提交。
#include "infrastructure/ApplicationController.h"
#include "services/OrderRules.h"
#include "services/DeadlineService.h"
#include "managers/SeatAllocator.h"

namespace rail {
ServiceResult ApplicationController::directOffer(const QString &id, int from, int to,
                                                 SeatClass type, int count, TransferRoute &out) const
{
    using Code = ServiceResult::Code;
    if (auto check = inventoryStatus(); !check.ok()) return check;
    const auto run = m_state.trains.findTrain(id);
    if (!run) return {Code::NotFound, "车次不存在，请重新选择"};
    if (count < 1 || count > orders::maxPassengers) return {Code::InvalidQuery, "乘车人数无效"};
    const auto start = run->stations.value(from);
    const auto time = now();
    BookingLeg leg{id, from, to, start.departureTime.date(), {}};
    if (auto check = BookingService::checkLeg(*run, leg, time, m_settings.departureCutoffMinutes, {});
        !check.ok()) return check;
    TransferRoute route;
    auto &trip = route.itinerary;
    if (auto fare = orders::sumFare(*run, from, to, type, trip.totalFare); !fare.ok()) return fare;
    if (auto price = orders::totalPrice({{id, from, to, {}, trip.totalFare, type}}, count, route.groupFare);
        !price.ok()) return price;
    int available = 0;
    if (auto seats = SeatAllocator::countAvailableSeats(*run, from, to, type, available); !seats.ok()) return seats;
    const auto &end = run->stations.at(to);
    trip.legs.append({id, start.stationName, end.stationName, from, to,
                      start.departureTime, end.arrivalTime, trip.totalFare});
    trip.totalDurationSeconds = start.departureTime.secsTo(end.arrivalTime);
    trip.availableSeatsByLeg.append(available);
    route.trainNumbers.append(run->trainNumber);
    route.seatClass = type;
    route.passengerCount = count;
    route.status = available >= count ? RouteStatus::AVAILABLE : RouteStatus::WAITLIST_REQUIRED;
    route.legStatus.append(route.status);
    if (auto status = DeadlineService::calculateDeadline(time, start.departureTime, m_settings, route.waitDeadline);
        !status.ok()) return status;
    out = std::move(route);
    return {Code::Success, {}};
}
} // namespace rail
