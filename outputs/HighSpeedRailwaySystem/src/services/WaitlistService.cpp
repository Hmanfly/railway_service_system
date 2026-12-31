// 提交和取消均复用正式票务锁，所有可失败的步骤只作用于候选状态。
#include "services/WaitlistService.h"
#include "services/BookingTransactionService.h"
#include "services/DeadlineService.h"
#include "services/JourneyRequest.h"
#include "services/OperationLogService.h"
#include "services/OrderRules.h"
#include "managers/SeatAllocator.h"
#include <QUuid>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;

bool sameQuote(const WaitOrder &a, const WaitOrder &b)
{
    if (a.ticketCount != b.ticketCount || a.expectedLegCount != b.expectedLegCount
        || a.passengerNames != b.passengerNames || a.phoneNumber != b.phoneNumber
        || a.idempotencyKey != b.idempotencyKey || a.trainNumbers != b.trainNumbers
        || a.maxWaitMinutes != b.maxWaitMinutes || a.departureCutoffMinutes != b.departureCutoffMinutes
        || a.requestedLegs.size() != b.requestedLegs.size() || a.furtherPreferences.size() != b.furtherPreferences.size())
        return false;
    for (int i = 0; i < b.expectedLegCount; ++i) {
        const auto &left = a.requestedLegs.at(i);
        const auto &right = b.requestedLegs.at(i);
        const auto &p = a.preferenceAt(i);
        const auto &q = b.preferenceAt(i);
        if (left.trainRunID != right.trainRunID || left.fromIndex != right.fromIndex || left.toIndex != right.toIndex
            || left.departureTime != right.departureTime || left.arrivalTime != right.arrivalTime || left.fare != right.fare
            || left.fromStation != right.fromStation || left.toStation != right.toStation
            || p.seatClass != q.seatClass || p.seatPosition != q.seatPosition
            || p.preferredCarriage != q.preferredCarriage || p.allowFallback != q.allowFallback) return false;
    }
    return true;
}
} // namespace

WaitlistService::WaitlistService(BookingState &state, const StateDataStore &store, const SystemSettings &settings,
                                 const ServiceResult &status, BookingService::Clock clock)
    : m_state(state), m_store(store), m_settings(settings), m_status(status), m_clock(std::move(clock)) {}

ServiceResult WaitlistService::availability() const
{
    return m_status.ok() ? m_store.checkCurrent(m_state) : m_status;
}

// 第一段不足也必须继续校验后续段。L 段各查一次车次链并试分配一次，额外保留 O(L) 报价。
ServiceResult WaitlistService::quote(const BookingState &state, const BookingRequest &request, WaitOrder &output) const
{
    WaitOrder w;
    w.createTime = w.updatedAt = m_clock();
    w.phoneNumber = request.phoneNumber;
    w.passengerNames = request.passengerNames;
    w.ticketCount = request.passengerCount;
    w.idempotencyKey = request.idempotencyKey;
    w.maxWaitMinutes = m_settings.maxWaitMinutes;
    w.departureCutoffMinutes = m_settings.departureCutoffMinutes;
    w.expectedLegCount = int(request.legs.size());
    auto result = orders::passengers(w.phoneNumber, w.passengerNames, w.ticketCount, w.idempotencyKey);
    if (!result.ok()) return result;
    if (auto check = journey::validate(request,state.trains,m_settings); !check.ok()) return check;
    bool shortage = false;
    std::optional<StationStop> previous;
    QVector<OrderLeg> prices;
    for (const auto &leg : request.legs) {
        if (!leg.selectedSeatIDs.isEmpty()) return {Code::InvalidQuery,"候补只接受位置和车厢偏好，不锁定具体座位"};
        const auto train = state.trains.findTrain(leg.runID);
        if (!train) return {Code::NotFound, "候补车次不存在"};
        result = BookingService::checkLeg(*train, leg, w.createTime, w.departureCutoffMinutes, previous);
        if (!result.ok()) return result;
        Money fare = 0;
        result = orders::sumFare(*train, leg.fromIndex, leg.toIndex, leg.preference.seatClass, fare);
        if (!result.ok()) return result;
        bool offered = false;
        for (const auto &seat : train->seats)
            if (seat.seatClass == leg.preference.seatClass) { offered = true; break; }
        if (!offered) return {Code::InvalidQuery, "所选车次没有该席别的物理座位"};
        SeatAllocationPlan plan;
        result = SeatAllocator::allocateSeats(*train, {leg.fromIndex, leg.toIndex, w.ticketCount, leg.preference}, plan);
        if (result.code == Code::InsufficientSeats) shortage = true;
        else if (!result.ok()) return result;
        const auto &from = train->stations.at(leg.fromIndex);
        previous = train->stations.at(leg.toIndex);
        w.appendLeg({leg.runID, from.stationName, previous->stationName, leg.fromIndex, leg.toIndex,
                     from.departureTime, previous->arrivalTime, fare}, leg.preference);
        w.trainNumbers.append(train->trainNumber);
        prices.append({leg.runID, leg.fromIndex, leg.toIndex, {}, fare, leg.preference.seatClass});
    }
    Money total = 0;
    result = orders::totalPrice(prices, w.ticketCount, total);
    if (!result.ok()) return result;
    result = DeadlineService::calculateDeadline(w.createTime, w.requestedLegs.first().departureTime, m_settings, w.deadline);
    if (!result.ok()) return result;
    if (!shortage) return {Code::InvalidQuery, "全部行程和乘客均可分配，请直接购票"};
    output = std::move(w);
    return {Code::Success, {}};
}

ServiceResult WaitlistService::validateWaitRequest(const BookingRequest &request) const
{
    WaitOrder preview;
    return previewWaitOrder(request, preview);
}

ServiceResult WaitlistService::previewWaitOrder(const BookingRequest &request, WaitOrder &output) const
{
    if (auto check = availability(); !check.ok()) return check;
    const auto &key = request.idempotencyKey;
    for (const auto &w : m_state.waitlist.getAllOrders())
        if (w.idempotencyKey == key || key == "fulfill-" + w.waitID) return {Code::DuplicateRequest, "重复候补请求"};
    for (const auto &o : m_state.orders.getAllOrders())
        if (o.idempotencyKey == key || (o.refund && o.refund->idempotencyKey == key))
            return {Code::DuplicateRequest, "请求标识已使用"};
    return quote(m_state, request, output);
}

ServiceResult WaitlistService::stage(StateData &data, WaitOrder &w)
{
    w.sequenceNumber = data.waitlist.getNextSequenceNumber();
    w.waitID = QString("W%1-%2").arg(w.sequenceNumber, 6, 10, QChar('0'))
               .arg(QUuid::createUuid().toString(QUuid::Id128).left(12).toUpper());
    if (auto result = data.waitlist.addWaitOrder(w); !result.ok()) return result;
    data.updatedAt = w.createTime;
    OperationLogService::append(data.journal, OperationType::Created, data.updatedAt, data.revision, {}, w.waitID);
    return {Code::Success, {}};
}

ServiceResult WaitlistService::createWaitOrder(const BookingRequest &request, WaitOrder &output, const WaitOrder *confirmed)
{
    if (!m_status.ok()) return m_status;
    WaitOrder w;
    auto insert = [&](const BookingState &disk, StateData &data) -> ServiceResult {
        if (auto result = quote(disk, request, w); !result.ok()) return result;
        if (confirmed && !sameQuote(*confirmed, w)) return {Code::StaleState, "候补行程或报价已变化，请重新确认"};
        return stage(data, w);
    };
    auto result = BookingTransactionService(m_state, m_store).transact(request.idempotencyKey, insert);
    if (result.ok()) output = std::move(w);
    return result;
}

ServiceResult WaitlistService::cancelWaitOrder(const QString &id, const QString &phone)
{
    if (!m_status.ok()) return m_status;
    auto cancel = [&](const BookingState &, StateData &data) -> ServiceResult {
        const auto w = data.waitlist.findWaitOrder(id);
        if (!w || w->phoneNumber != phone) return {Code::NotFound, "候补编号或联系手机号不匹配"};
        if (w->status == WaitStatus::FULFILLED) return {Code::InUse, "已兑现，请进入正式订单办理退票"};
        if (w->status != WaitStatus::WAITING) return {Code::InvalidData, "候补已经结束"};
        data.updatedAt = m_clock();
        if (DeadlineService::isExpired(*w, data.updatedAt)) return {Code::CutoffPassed, "已到候补截止时间"};
        if (auto result = data.waitlist.cancelWaitOrder(id, data.updatedAt); !result.ok()) return result;
        OperationLogService::append(data.journal, OperationType::Cancelled, data.updatedAt, data.revision, {}, id);
        return {Code::Success, {}};
    };
    return BookingTransactionService(m_state, m_store).transact({}, cancel);
}

std::optional<WaitOrder> WaitlistService::findWaitOrder(const QString &id) const { return m_state.waitlist.findWaitOrder(id); }
QVector<WaitOrder> WaitlistService::findByPhone(const QString &phone) const { return m_state.waitlist.findByPhone(phone); }
QVector<WaitOrder> WaitlistService::getWaitingList() const { return m_state.waitlist.getWaitingOrders(); }
QVector<WaitOrder> WaitlistService::history() const { return m_state.waitlist.getHistoryOrders(); }
} // namespace rail
