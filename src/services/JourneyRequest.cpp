// 购票和候补共享的线路约束。预览和持锁重读都须审核当前时刻表和用户选中的原报价。
#include "services/JourneyRequest.h"
#include "services/OrderRules.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QSet>

namespace rail::journey {
using Code = ServiceResult::Code;
BookingRequest fromRoute(const TransferRoute &route, const QString &key)
{
    BookingRequest request;
    request.idempotencyKey = key;
    request.passengerCount = route.passengerCount;
    request.selection = route;
    for (const auto &edge : route.itinerary.legs) {
        SeatPreference preference;
        preference.seatClass = route.seatClass;
        request.legs.append({edge.trainRunID,edge.fromIndex,edge.toIndex,edge.departureTime.date(),preference,{}});
    }
    return request;
}

ServiceResult validate(const BookingRequest &request, const TrainManager &trains, const SystemSettings &settings)
{
    const auto count = request.legs.size();
    if (!count || count - 1 > settings.maxTransfers) return {Code::InvalidQuery,"行程为空或超过系统允许的换乘次数"};
    const auto &offer = request.selection;
    if (offer && (offer->itinerary.legs.size() != count || offer->trainNumbers.size() != count
                  || offer->passengerCount != request.passengerCount))
        return {Code::StaleState,"行程段数或人数变化，请重新选择路线"};
    QSet<QString> used, visited;
    std::optional<StationStop> previous;
    QVector<OrderLeg> prices;
    for (int i = 0; i < count; ++i) {
        const auto &leg = request.legs.at(i);
        if (used.contains(leg.runID)) return {Code::InvalidQuery,"不能重复使用同一运行实例"};
        used.insert(leg.runID);
        auto train = trains.findTrain(leg.runID);
        if (!train) return {Code::NotFound,"运行实例已不存在，请重新查询"};
        Money price = 0;
        auto check = orders::sumFare(*train,leg.fromIndex,leg.toIndex,leg.preference.seatClass,price);
        if (!check.ok()) return check;
        const auto &from = train->stations.at(leg.fromIndex);
        const auto &to = train->stations.at(leg.toIndex);
        if (leg.boardingDate != from.departureTime.date()) return {Code::InvalidQuery,"上车日期不一致"};
        if (previous) {
            if (auto link = orders::connectStops(*previous,from); !link.ok()) return link;
            if (previous->arrivalTime.msecsTo(from.departureTime) < 60000LL * settings.minTransferMinutes)
                return {Code::InvalidQuery,"换乘时间不足，请重新查询"};
        } else visited.insert(from.stationName);
        previous = to;
        for (int j = leg.fromIndex + 1; j <= leg.toIndex; ++j) {
            const auto &name = train->stations.at(j).stationName;
            if (visited.contains(name)) return {Code::InvalidQuery,"行程重复经过同一车站"};
            visited.insert(name);
        }
        if (!offer) continue;
        const auto &e = offer->itinerary.legs.at(i);
        if (e.trainRunID != leg.runID || offer->trainNumbers.at(i) != train->trainNumber
            || e.fromIndex != leg.fromIndex || e.toIndex != leg.toIndex || offer->seatClass != leg.preference.seatClass
            || e.fromStation != from.stationName || e.toStation != to.stationName || e.fare != price
            || e.departureTime != from.departureTime || e.arrivalTime != to.arrivalTime)
            return {Code::StaleState,QString("第 %1 段时刻、车次或报价变化，请重新查询并确认").arg(i+1)};
        prices.append({leg.runID,leg.fromIndex,leg.toIndex,{},price,leg.preference.seatClass});
    }
    Money total = 0;
    if (offer && (!orders::totalPrice(prices,request.passengerCount,total).ok() || offer->groupFare != total
                  || offer->itinerary.totalFare != total / request.passengerCount))
        return {Code::StaleState,"行程合计变化，请重新确认"};
    return {Code::Success,{}};
}

// 使用长度前缀编码各字段，消除姓名与座位 ID 中分隔符的歧义。摘要只在本进程内参与确认。
QByteArray fingerprint(const BookingRequest &r, const QByteArray &trainDigest)
{
    QByteArray bytes;
    QDataStream out(&bytes,QIODevice::WriteOnly);
    out << trainDigest << r.phoneNumber << r.passengerNames << r.passengerCount << r.idempotencyKey << bool(r.selection);
    for (const auto &leg : r.legs) {
        const auto &p = leg.preference;
        out << leg.runID << leg.fromIndex << leg.toIndex << leg.boardingDate << int(p.seatClass)
            << (p.seatPosition ? int(*p.seatPosition) : -1) << p.preferredCarriage.value_or(0)
            << p.allowFallback << leg.selectedSeatIDs;
    }
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}

bool matches(const BookingRequest &r, const Order &order, const BookingPreview *shown)
{
    if (r.passengerCount != order.ticketCount || r.passengerNames != order.passengerNames
        || r.phoneNumber != order.phoneNumber || r.legs.size() != order.legs.size()) return false;
    if (shown && (shown->totalAmount != order.totalAmount || shown->legs.size() != order.legs.size())) return false;
    if (r.selection && (r.selection->groupFare != order.totalAmount || r.selection->itinerary.legs.size() != r.legs.size()
        || r.selection->itinerary.totalFare != order.totalAmount / order.ticketCount)) return false;
    for (int i = 0; i < r.legs.size(); ++i) {
        const auto &leg = r.legs.at(i);
        const auto &saved = order.legs.at(i);
        if (leg.runID != saved.runID || leg.fromIndex != saved.fromIndex || leg.toIndex != saved.toIndex
            || leg.preference.seatClass != saved.seatClass
            || (!leg.selectedSeatIDs.isEmpty() && leg.selectedSeatIDs != saved.seatIDs)) return false;
        if (r.selection && r.selection->itinerary.legs.at(i).fare != saved.farePerTicket) return false;
        if (shown) {
            const auto &old = shown->legs.at(i);
            if (old.farePerTicket != saved.farePerTicket || old.seatIDs != saved.seatIDs
                || old.runID != saved.runID || old.fromIndex != saved.fromIndex || old.toIndex != saved.toIndex
                || old.seatClass != saved.seatClass) return false;
        }
    }
    return true;
}
} // namespace rail::journey
