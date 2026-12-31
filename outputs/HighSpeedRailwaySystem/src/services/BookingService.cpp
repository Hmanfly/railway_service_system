// 用统一的区间票价、座位分配与事务接口执行购票。查询只返回值和展示所需的物理属性。
#include "services/BookingService.h"
#include "services/JourneyRequest.h"
#include "services/BookingTransactionService.h"
#include "services/OrderRules.h"
#include "managers/SeatAllocator.h"
#include <QHash>
#include <QUuid>
#include <utility>

namespace rail {
using Code = ServiceResult::Code;

ServiceResult BookingService::checkLeg(const Train &train, const BookingLeg &leg, const QDateTime &now,
                       int cutoffMinutes, const std::optional<StationStop> &previous)
{
    if (leg.fromIndex < 0 || leg.fromIndex >= leg.toIndex || leg.toIndex >= train.stations.size())
        return {Code::InvalidInterval, "出发站或到达站索引无效，请检查乘车方向"};
    const auto &start = train.stations.at(leg.fromIndex);
    const auto &end = train.stations.at(leg.toIndex);
    const auto &departure = start.departureTime;
    if (!departure.isValid() || !end.arrivalTime.isValid() || departure >= end.arrivalTime
        || leg.boardingDate != departure.date())
        return {Code::InvalidQuery, "上车日期与所选区间的实际时刻不符"};
    // 直接比较完整时间点。正好到截止时刻也不能再受理，跨午夜和异地偏移均可处理。
    if (!now.isValid() || cutoffMinutes < 0 || now.msecsTo(departure) <= qint64(cutoffMinutes) * 60000)
        return {Code::CutoffPassed, QString("已停止售票，需在发车前 %1 分钟以前提交").arg(cutoffMinutes)};
    if (previous)
        return orders::connectStops(*previous, start);
    return {Code::Success, {}};
}

namespace {
// 手选只校验原座位，绝不在失败时转为自动替换。座位顺序就是乘客顺序。
ServiceResult selectSeats(const Train &train, const BookingLeg &leg, int count, SeatAllocationPlan &plan)
{
    const SeatRequest request{leg.fromIndex,leg.toIndex,count,leg.preference};
    if (leg.selectedSeatIDs.isEmpty()) return SeatAllocator::allocateSeats(train,request,plan);
    plan = {train.runID,leg.fromIndex,leg.toIndex,leg.preference.seatClass,count,leg.selectedSeatIDs,true,"手动选座"};
    if (auto status = SeatAllocator::validateSeatSelection(train,plan); !status.ok())
        return {status.code,"手选座位无效或已被占用，请重新选座。"+status.message};
    QStringList permitted;
    if (auto check = SeatAllocator::findAvailableSeats(train,request,permitted); !check.ok()) return check;
    for (const auto &id : leg.selectedSeatIDs)
        if (!permitted.contains(id)) return {Code::InvalidQuery,"手选座位不符合当前偏好，请重新选座"};
    return {Code::Success,{}};
}

bool sameOffer(const BookingPreview &shown, const BookingPreview &fresh)
{
    if (shown.confirmation != fresh.confirmation || shown.revision != fresh.revision || shown.totalAmount != fresh.totalAmount
        || shown.legs.size() != fresh.legs.size())
        return false;
    for (qsizetype i = 0; i < shown.legs.size(); ++i) {
        const auto &before = shown.legs.at(i);
        const auto &after = fresh.legs.at(i);
        if (before.runID != after.runID || before.fromIndex != after.fromIndex || before.toIndex != after.toIndex
            || before.seatClass != after.seatClass || before.seatIDs != after.seatIDs
            || before.farePerTicket != after.farePerTicket)
            return false;
    }
    return true;
}
} // namespace

BookingService::BookingService(BookingState &state, const StateDataStore &store,
                               const SystemSettings &settings, const ServiceResult &status, Clock clock)
    : m_state(state), m_store(store), m_settings(settings), m_status(status), m_clock(std::move(clock)) {}

ServiceResult BookingService::availability() const
{
    return m_status.ok() ? m_store.checkCurrent(m_state) : m_status;
}

ServiceResult BookingService::previewSeats(const BookingLeg &leg,int count,SeatAllocationPlan &output) const
{
    if (auto status=availability(); !status.ok()) return status;
    const auto train=m_state.trains.findTrain(leg.runID);
    if (!train) return {Code::NotFound,"未找到选座车次"};
    return selectSeats(*train,leg,count,output);
}

ServiceResult BookingService::validateBookingRequest(const BookingRequest &request) const
{
    BookingPreview preview;
    return previewBooking(request, preview);
}

ServiceResult BookingService::previewBooking(const BookingRequest &request, BookingPreview &output) const
{
    if (auto status = availability(); !status.ok())
        return status;
    return plan(m_state, request, m_clock(), output);
}

// 预览和锁内确认共用同一计算。只接受明确给出的行程，不在这里搜索中转路线。
ServiceResult BookingService::plan(const BookingState &state, const BookingRequest &request,
                                   const QDateTime &now, BookingPreview &output) const
{
    const auto check = orders::passengers(request.phoneNumber, request.passengerNames,
                                           request.passengerCount, request.idempotencyKey);
    if (!check.ok())
        return check;
    if (auto valid = journey::validate(request, state.trains, m_settings); !valid.ok()) return valid;
    BookingPreview candidate;
    candidate.revision = state.revision;
    candidate.confirmation = journey::fingerprint(request, state.trainDigest);
    // 每个 runID 在行程中仅出现一次。按需复制涉及的车次，临时占用永不对外发布。
    TrainManager trial;
    std::optional<StationStop> previous;
    for (const auto &leg : request.legs) {
        const auto train = state.trains.findTrain(leg.runID);
        if (!train)
            return {Code::NotFound, "找不到运行实例 " + leg.runID};
        auto status = checkLeg(*train, leg, now, m_settings.departureCutoffMinutes, previous);
        if (!status.ok())
            return status;
        Money price = 0;
        status = orders::sumFare(*train, leg.fromIndex, leg.toIndex, leg.preference.seatClass, price);
        if (!status.ok())
            return status;
        SeatAllocationPlan allocation;
        if (auto result = selectSeats(*train,leg,request.passengerCount,allocation); !result.ok())
            return {result.code,QString("第 %1 段 %2 · ").arg(candidate.legs.size()+1).arg(train->trainNumber)+result.message};
        if (auto added = trial.addTrain(*train); !added.ok()) return added;
        if (auto staged = SeatAllocator::reserveSeats(trial,{allocation},request.idempotencyKey); !staged.ok())
            return staged;
        candidate.legs.append({leg.runID, leg.fromIndex, leg.toIndex, allocation.selectedSeatIDs,
                               price, leg.preference.seatClass});
        candidate.explanations.append(allocation.explanation);
        previous = train->stations.at(leg.toIndex);
    }
    auto total = orders::totalPrice(candidate.legs, request.passengerCount, candidate.totalAmount);
    if (!total.ok())
        return total;
    output = std::move(candidate);
    return {Code::Success, {}};
}

ServiceResult BookingService::makeOrder(const BookingRequest &request, const BookingPreview &fresh,
                                         const QDateTime &now, qint64 sequence, bool demo, Order &order)
{
    // 序号随订单同文件提交。随机后缀降低从上一版备份恢复后与外部旧票号重合的风险。
    const auto prefix = demo ? QString("DEMO-") : QString("AR-");
    order.orderID = prefix + QString("%1-").arg(sequence, 8, 10, QChar('0'))
                    + QUuid::createUuid().toString(QUuid::Id128).left(12).toUpper();
    order.phoneNumber = request.phoneNumber;
    order.createTime = order.updatedAt = now;
    order.ticketCount = request.passengerCount;
    order.passengerNames = request.passengerNames;
    order.idempotencyKey = request.idempotencyKey;
    order.expectedLegCount = static_cast<int>(request.legs.size());
    order.legs = fresh.legs;
    order.totalAmount = fresh.totalAmount;
    return orders::validate(order);
}

ServiceResult BookingService::createBooking(const BookingRequest &request, Order &output,
                                            const BookingPreview *confirmed)
{
    if (!m_status.ok())
        return m_status;
    // 去重早于余票校验，最后一张票被同一次请求买走时，重试仍能得到明确的重复提示。
    auto build = [&](const BookingState &latest, Order &order) -> ServiceResult {
        const auto now = m_clock();
        BookingPreview fresh;
        if (auto result = plan(latest, request, now, fresh); !result.ok())
            return result;
        if (confirmed && !sameOffer(*confirmed, fresh))
            return {Code::StaleState, "已确认的座位、票价或版本变化，请重新预览"};
        return makeOrder(request, fresh, now, latest.nextOrderSequence, m_store.isDemo(), order);
    };
    BookingTransactionService::Replay replay;
    if (request.selection || request.legs.size() > 1) {
        replay = [&](const Order &saved) -> ServiceResult {
            // 购票重试核对首次出票快照，返回的仍是该订单的最新状态。
            auto issued=saved;
            if (!saved.changeHistory.isEmpty()) {
                issued.legs=saved.changeHistory.first().previousLegs;
                issued.totalAmount=saved.changeHistory.first().previousAmount;
            }
            if (!journey::matches(request,issued,confirmed)
                || (confirmed && confirmed->confirmation != journey::fingerprint(request,m_state.trainDigest)))
                return {Code::DuplicateRequest,"该请求编号关联了不同的乘客、路线、座位或金额"};
            // 重试不再分配座位，也不受售票截止影响。仍须核对原报价和实际乘车日。
            auto rules = m_settings;
            rules.maxTransfers = int(request.legs.size());
            rules.minTransferMinutes = 0;
            if (!journey::validate(request,m_state.trains,rules).ok())
                return {Code::DuplicateRequest,"重复请求的时刻或报价不同"};
            return {Code::Success,"已返回原订单"};
        };
    }
    return BookingTransactionService(m_state,m_store).append(build,output,request.idempotencyKey,replay);
}

std::optional<Order> BookingService::findBooking(const QString &id) const
{
    return m_state.orders.findOrder(id.trimmed());
}

QVector<Order> BookingService::findBookingsByPhone(const QString &phone) const
{
    return m_state.orders.findByPhone(phone.trimmed());
}

QVector<Order> BookingService::getBookingHistory(const QString &keyword,
                                                std::optional<OrderStatus> filter, bool newestFirst) const
{
    const QString key = keyword.trimmed();
    SinglyLinkedList<Order> matches;
    for (const auto &order : m_state.orders.getAllOrders()) {
        if (filter && *filter != order.status)
            continue;
        if (key.isEmpty() || order.phoneNumber == key || order.orderID == key)
            matches.pushBack(order);
    }
    matches.mergeSort([newestFirst](const Order &left, const Order &right) {
        return newestFirst ? left.createTime > right.createTime : left.createTime < right.createTime;
    });
    QVector<Order> result;
    matches.forEach([&](const Order &order) { result.append(order); });
    return result;
}

LegInfo BookingService::describe(const OrderLeg &leg) const
{
    const auto train = m_state.trains.findTrain(leg.runID);
    if (!train || leg.fromIndex < 0 || leg.fromIndex >= leg.toIndex || leg.toIndex >= train->stations.size())
        return {};
    LegInfo info{train->trainNumber, train->stations.at(leg.fromIndex), train->stations.at(leg.toIndex), {}};
    QHash<QString, SeatInfo> seats;
    for (const auto &seat : train->seats)
        seats.insert(seat.seatID, {seat.carriageNumber, seat.rowNumber, seat.seatLabel, seat.seatPosition});
    for (const auto &id : leg.seatIDs) {
        if (!seats.contains(id))
            return {};
        info.seats.append(seats.value(id));
    }
    return info;
}
} // namespace rail
