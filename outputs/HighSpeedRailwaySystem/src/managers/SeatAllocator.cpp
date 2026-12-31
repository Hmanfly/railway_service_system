// 区间边界、实际余票、整批校验和提交。只在完整的候选快照上暂存修改。
#include "managers/SeatAllocator.h"

#include "managers/TrainManager.h"
#include <QHash>
#include <QSet>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;

// 管理器也接受内存数据。即使绕过 JSON 导入，也不能把一个物理位置算成两张票。
ServiceResult checkDefinitions(const Train &train)
{
    QSet<QString> ids;
    QSet<QString> places;
    for (const auto &seat : train.seats) {
        if (seat.seatID.trimmed().isEmpty() || ids.contains(seat.seatID))
            return {Code::InvalidID, "座位编号为空或重复"};
        ids.insert(seat.seatID);
        if (seat.carriageNumber <= 0 || seat.rowNumber <= 0 || seat.seatLabel.trimmed().isEmpty())
            return {Code::InvalidData, "物理座位缺少有效的车厢、排号或标签"};
        const auto place = QString("%1/%2/").arg(seat.carriageNumber).arg(seat.rowNumber)
                           + seat.seatLabel;
        if (places.contains(place))
            return {Code::InvalidData, "物理座位位置重复"};
        places.insert(place);
    }
    return {Code::Success, {}};
}

// 先把计划中的 ID 解析为互异的物理座位。席别、区间和人数都是硬约束。
ServiceResult locateSeats(const Train &train, const SeatAllocationPlan &plan,
                          QVector<qsizetype> &indices)
{
    if (plan.runID != train.runID || plan.runID.trimmed().isEmpty())
        return {Code::InvalidID, "方案与运行实例不匹配"};
    if (plan.passengerCount <= 0 || plan.selectedSeatIDs.size() != plan.passengerCount)
        return {Code::InvalidData, "乘车人数与选座数量不符"};
    QSet<QString> pending;
    for (const auto &id : plan.selectedSeatIDs) {
        if (id.trimmed().isEmpty() || pending.contains(id))
            return {Code::InvalidID, "座位编号为空或重复，" + id};
        pending.insert(id);
    }
    for (qsizetype i = 0; i < train.seats.size(); ++i) {
        const auto &seat = train.seats.at(i);
        if (!pending.remove(seat.seatID))
            continue;
        if (seat.seatClass != plan.seatClass)
            return {Code::InvalidData, seat.seatID + " 席别与方案不符"};
        indices.append(i);
    }
    if (!pending.isEmpty())
        return {Code::NotFound, "找不到座位 " + *pending.cbegin()};
    return {Code::Success, {}};
}

} // namespace

bool SeatAllocator::hasReservations(const Train &train)
{
    for (const auto &seat : train.seats) {
        for (const auto &owner : seat.occupiedByOrderID) {
            if (!owner.isEmpty())
                return true;
        }
    }
    return false;
}

ServiceResult SeatAllocator::initializeInventory(Train &train)
{
    if (train.stations.size() < 2 || train.runID.trimmed().isEmpty())
        return {Code::InvalidData, "初始化需要有效运行编号及至少两个站点"};
    if (auto result = checkDefinitions(train); !result.ok())
        return result;
    if (hasReservations(train))
        return {Code::InUse, "已占用座位仅允许通过订单恢复服务重建"};
    // n 个站之间只有 n-1 段。第 i 格表示从第 i 站出发至第 i+1 站到达的行驶区间。
    for (auto &seat : train.seats)
        seat.occupiedByOrderID.fill(QString(), train.stations.size() - 1);
    return {Code::Success, {}};
}

bool SeatAllocator::isSeatAvailable(const Seat &seat, int from, int to, const QString &ignoreOrderID)
{
    if (from < 0 || from >= to || to > seat.occupiedByOrderID.size())
        return false;
    // [from,to) 不含下车站之后的一格。因而 A→B 和 B→D 可复用，任何一格冲突则整段不可用。
    for (int i = from; i < to; ++i) {
        const auto &owner = seat.occupiedByOrderID.at(i);
        if (!owner.isEmpty() && owner != ignoreOrderID)
            return false;
    }
    return true;
}

ServiceResult SeatAllocator::checkRange(const Train &train, int from, int to, SeatClass type)
{
    if (from < 0 || from >= to || to >= train.stations.size())
        return {Code::InvalidInterval, "乘车区间越界或起止站顺序错误"};
    if (type != SeatClass::Second && type != SeatClass::First && type != SeatClass::Business)
        return {Code::InvalidData, "席别无效"};
    if (auto result = checkDefinitions(train); !result.ok())
        return result;
    for (const auto &seat : train.seats) {
        if (seat.occupiedByOrderID.size() != train.stations.size() - 1)
            return {Code::InventoryUnavailable, train.runID + " 的座位区间库存尚未正确初始化"};
    }
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::countAvailableSeats(const Train &train, int from, int to,
                                                  SeatClass type, int &count)
{
    if (auto check = checkRange(train, from, to, type); !check.ok())
        return check;
    // 每张票须由同一个座位覆盖整个乘车区间。逐段取余票最小值会把不同座位拼成一张票。
    int available = 0;
    for (const auto &seat : train.seats) {
        if (seat.seatClass == type && isSeatAvailable(seat, from, to))
            ++available;
    }
    count = available;
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::inspect(const Train &train, int from, int to, SeatClass type,
                                      SeatInventoryView &output)
{
    SeatInventoryView view;
    auto status = countAvailableSeats(train, from, to, type, view.availableSeatCount);
    if (!status.ok())
        return status;
    view.runID = train.runID;
    view.trainNumber = train.trainNumber;
    view.seatClass = type;
    view.fromIndex = from;
    view.toIndex = to;
    for (const auto &stop : train.stations)
        view.stations.append(stop.stationName);
    QHash<QString, int> owners;
    for (const auto &seat : train.seats) {
        if (seat.seatClass != type)
            continue;
        SeatInventoryRow row;
        row.carriageNumber = seat.carriageNumber;
        row.seatID = seat.seatID;
        row.rowNumber = seat.rowNumber;
        row.seatLabel = seat.seatLabel;
        row.position = seat.seatPosition;
        row.available = isSeatAvailable(seat, from, to);
        for (const auto &id : seat.occupiedByOrderID) {
            if (!id.isEmpty() && !owners.contains(id))
                owners.insert(id, static_cast<int>(owners.size()) + 1);
            row.owners.append(owners.value(id, 0));
        }
        view.rows.append(std::move(row));
    }
    output = std::move(view);
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::validateSeatSelection(const Train &train, const SeatAllocationPlan &plan)
{
    QVector<qsizetype> indices;
    return checkedIndices(train, plan, indices);
}

ServiceResult SeatAllocator::checkedIndices(const Train &train, const SeatAllocationPlan &plan,
                                            QVector<qsizetype> &indices, const QString &releaseOwner)
{
    if (auto check = checkRange(train, plan.fromIndex, plan.toIndex, plan.seatClass); !check.ok())
        return check;
    if (auto check = locateSeats(train, plan, indices); !check.ok())
        return check;
    for (auto index : indices) {
        const auto &seat = train.seats.at(index);
        if (!releaseOwner.isEmpty()) {
            // 逐格验证所有权。空闲也拒绝，拦截重复释放及跨出原订区间的请求。
            for (int i = plan.fromIndex; i < plan.toIndex; ++i) {
                if (seat.occupiedByOrderID.at(i) != releaseOwner)
                    return {Code::SeatConflict, seat.seatID + " 的指定区间不完全属于该订单"};
            }
        } else if (!isSeatAvailable(seat, plan.fromIndex, plan.toIndex))
            return {Code::SeatConflict, train.runID + " 的座位 " + seat.seatID + " 在所选区间已有占用"};
    }
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::validatePhysicalSeats(const Train &train, const SeatAllocationPlan &plan)
{
    if (auto check = checkRange(train, plan.fromIndex, plan.toIndex, plan.seatClass); !check.ok())
        return check;
    QVector<qsizetype> indices;
    return locateSeats(train, plan, indices);
}

ServiceResult SeatAllocator::stage(Train &train, const SeatAllocationPlan &plan,
                                   const QString &orderID, Action action)
{
    if (orderID.trimmed().isEmpty())
        return {Code::InvalidID, "订单号不能为空"};
    QVector<qsizetype> indices;
    const auto releaseOwner = action == Action::Release ? orderID : QString();
    if (auto check = checkedIndices(train, plan, indices, releaseOwner); !check.ok())
        return check;
    const auto owner = action == Action::Reserve ? orderID : QString();
    for (auto index : indices) {
        auto &segments = train.seats[index].occupiedByOrderID;
        for (int i = plan.fromIndex; i < plan.toIndex; ++i)
            segments[i] = owner;
    }
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::commit(TrainManager &manager, const QVector<SeatAllocationPlan> &plans,
                                    const QString &orderID, Action action)
{
    if (plans.isEmpty())
        return {Code::InvalidData, "库存操作至少需要一个行程段"};
    // 生成方案到提交之间库存可能已变。重新取快照，依次检查暂存修改，可发现批内重叠。
    // 在最后一段也成功之前不修改管理器，失败只需销毁局部快照。
    auto snapshot = manager.getAllTrains();
    QHash<QString, qsizetype> byRun;
    for (qsizetype i = 0; i < snapshot.size(); ++i)
        byRun.insert(snapshot.at(i).runID, i);
    for (const auto &plan : plans) {
        if (action == Action::Reserve && plan.passengerCount != plans.first().passengerCount)
            return {Code::InvalidData, "同一订单的各段乘车人数必须一致"};
        const auto index = byRun.value(plan.runID, -1);
        if (index < 0)
            return {Code::NotFound, "找不到运行实例 " + plan.runID};
        if (auto result = stage(snapshot[index], plan, orderID, action); !result.ok())
            return result;
    }
    return manager.publishInventory(snapshot);
}

ServiceResult SeatAllocator::reserveSeats(TrainManager &manager,
                                          const QVector<SeatAllocationPlan> &plans,
                                          const QString &orderID)
{
    return commit(manager, plans, orderID, Action::Reserve);
}

ServiceResult SeatAllocator::releaseSeats(TrainManager &manager,
                                          const QVector<SeatAllocationPlan> &plans,
                                          const QString &orderID)
{
    return commit(manager, plans, orderID, Action::Release);
}

} // namespace rail
