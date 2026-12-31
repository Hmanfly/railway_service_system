// 提交点在 QSaveFile::commit。此前所有可失败步骤只接触候选数据，此后只做无失败交换。
#include "../infrastructure/JournalMirror.h"
#include "services/BookingTransactionService.h"
#include "services/OperationLogService.h"
#include "managers/SeatAllocator.h"
#include <QLockFile>
#include <QFileInfo>
#include <limits>
#include <type_traits>

namespace rail {
namespace {
using Code = ServiceResult::Code;
const ServiceResult busy{Code::Locked, "另一实例正在更新订单，请稍后重试"};

} // namespace

// 兼容管理层的独立库存接口。拒绝在有未入账占用或未保存的编辑时覆盖内存。
bool BookingTransactionService::sameInventory(const TrainManager &left, const TrainManager &right)
{
    const auto current = left.getAllTrains();
    const auto disk = right.getAllTrains();
    if (current.size() != disk.size())
        return false;
    for (qsizetype i = 0; i < current.size(); ++i) {
        const auto &active = current.at(i);
        const auto &saved = disk.at(i);
        if (active.runID != saved.runID || active.seats.size() != saved.seats.size()
            || active.trainNumber != saved.trainNumber || active.serviceDate != saved.serviceDate
            || active.segmentFares != saved.segmentFares || active.stations.size() != saved.stations.size())
            return false;
        for (qsizetype j = 0; j < active.seats.size(); ++j) {
            const auto &seat = active.seats.at(j);
            const auto &other = saved.seats.at(j);
            if (seat.seatID != other.seatID || seat.occupiedByOrderID != other.occupiedByOrderID
                || seat.carriageNumber != other.carriageNumber || seat.rowNumber != other.rowNumber
                || seat.seatPosition != other.seatPosition || seat.seatLabel != other.seatLabel
                || seat.seatClass != other.seatClass)
                return false;
        }
        for (qsizetype j = 0; j < active.stations.size(); ++j) {
            const auto &stop = active.stations.at(j);
            const auto &other = saved.stations.at(j);
            if (stop.stationName != other.stationName || stop.arrivalTime != other.arrivalTime
                || stop.departureTime != other.departureTime)
                return false;
        }
    }
    return true;
}

ServiceResult BookingTransactionService::restore()
{
    const auto &dir = m_store.m_directory;
    if (!dir.exists("trains.json") && !dir.exists("state.json") && !dir.exists("backup/state.json")
        && !QFileInfo(dir.filePath("trains.json")).isSymLink()
        && !QFileInfo(dir.filePath("state.json")).isSymLink()
        && !QFileInfo(dir.filePath("backup/state.json")).isSymLink())
        return {Code::NotFound, "未找到 trains.json"};
    QLockFile lock(m_store.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return lock.error() == QLockFile::LockFailedError ? busy
              : ServiceResult{Code::WriteError, "无法建立订单锁，请检查目录和写入权限"};
    BookingState candidate;
    QVector<Train> definitions;
    QByteArray digest;
    auto trains = JsonDataStore(dir.path()).loadTrains(definitions, digest);
    if (!trains.ok()) {
        if (trains.code == Code::NotFound)
            return {Code::InventoryUnavailable, "缺少 trains.json，无法恢复 state.json"};
        return trains;
    }
    QByteArray original;
    auto read = m_store.load(definitions, candidate, original, m_live.revision == 0);
    if (!read.ok())
        return {Code::InventoryUnavailable, "state.json 恢复失败，" + read.message};
    if (candidate.revision < m_live.revision)
        return {Code::InventoryUnavailable, "state.json 版本回退，已保留旧库存，请核对文件"};
    if (!m_live.revision) {
        for (const auto &train : m_live.trains.getAllTrains()) {
            if (SeatAllocator::hasReservations(train))
                return {Code::InUse, "当前已有未入账的内存占用，已阻止重载"};
        }
    }
    candidate.trainDigest = digest;
    if (read.message.isEmpty())
        read.message = QString("已加载 %1 个车次实例  ·  %2 笔订单").arg(definitions.size()).arg(candidate.orders.getOrderCount());
    m_live.swap(candidate);
    return read;
}

ServiceResult BookingTransactionService::stageOrder(StateData &data, const Order &order)
{
    if (!occupiesInventory(order.status))
        return {Code::InvalidData, "购票只能追加有效订单"};
    data.orders.append(order);
    OperationLogService::append(data.journal, OperationType::Booking, order.createTime, data.revision, order.orderID);
    if (order.legs.size() > 1)
        data.journal.logs.last().description = OperationLogService::journeyDescription(order);
    data.updatedAt = order.updatedAt;
    ++data.nextOrderSequence;
    return {Code::Success, {}};
}

ServiceResult BookingTransactionService::append(const Builder &builder, Order &output,
                                                 const QString &requestKey, const Replay &repeatPurchase)
{
    Order order;
    auto insert = [&](const BookingState &disk, StateData &data) -> ServiceResult {
        // 已持有共享目录锁，磁盘快照、修订和库存均已校验。释放事件与活动队列
        // 同时存在时先让候补有序试配。这里直接退回，避免嵌套获取同一把锁。
        if (!disk.journal.pending.isEmpty() && disk.waitlist.getWaitingCount())
            return {Code::InUse, "释放库存正在优先处理候补，请稍后重新查询并确认"};
        if (data.nextOrderSequence == std::numeric_limits<qint64>::max())
            return {Code::InvalidData, "订单序号已达上限"};
        if (auto result = builder(disk, order); !result.ok())
            return result;
        return stageOrder(data, order);
    };
    // 购票和退款的回执回调严格分开，同键不能跨业务重放。
    Replay replay;
    if (repeatPurchase) {
        replay = [&](const Order &saved) {
            auto checked = repeatPurchase(saved);
            if (checked.ok()) order = saved;
            return checked;
        };
    }
    const auto result = transact(requestKey, insert, {}, {}, replay);
    static_assert(std::is_nothrow_swappable_v<Order>);
    if (result.ok())
        std::swap(output, order);
    return result;
}

// 锁内仅基于重新校验的磁盘快照构造下一版。业务回调只修改临时订单集合，
// 统一重放后可额外检查新旧库存差异。任一检查失败都无需反向修改正式内存。
ServiceResult BookingTransactionService::transact(const QString &key, const Change &change,
                                                   const Replay &replay, const Verify &verify,
                                                   const Replay &repeatPurchase, const ChangeReplay &repeatChange)
{
    QLockFile lock(m_store.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return lock.error() == QLockFile::LockFailedError ? busy
              : ServiceResult{Code::WriteError, "无法建立订单锁，请检查目录和写入权限"};
    QVector<Train> definitions;
    QByteArray digest, original;
    const auto trains = JsonDataStore(m_store.m_directory.path()).loadTrains(definitions, digest);
    if (!trains.ok() || digest != m_live.trainDigest)
        return {Code::StaleState, "车次定义有变化，请重新加载"};
    BookingState disk;
    auto read = m_store.load(definitions, disk, original, false);
    if (!read.ok())
        return {Code::InventoryUnavailable, "state.json 校验失败，" + read.message};
    // 先识别另一实例刚提交的同一请求。只有业务层验证身份后才可重放退票凭证。
    const auto orders = disk.orders.getAllOrders();
    if (!key.isEmpty()) {
        for (const auto &wait : disk.waitlist.getAllOrders()) {
            if (key == "fulfill-" + wait.waitID)
                return {Code::DuplicateRequest, "该标识已保留给自动出票"};
            if (wait.idempotencyKey == key) return {Code::DuplicateRequest, "该标识已用于候补"};
        }
        for (const auto &item : orders) {
            for (const auto &receipt:item.changeHistory) {
                if (receipt.idempotencyKey!=key) continue;
                if (repeatChange) return repeatChange(receipt);
                return {Code::DuplicateRequest,"该标识已用于改签"};
            }
            if (item.idempotencyKey == key) {
                if (repeatPurchase) return repeatPurchase(item);
                if (replay)
                    return {Code::DuplicateRequest, "该标识已用于购票"};
                return {Code::DuplicateRequest, "该请求已提交，请查询订单 " + item.orderID};
            }
            if (item.refund && item.refund->idempotencyKey == key) {
                if (replay)
                    return replay(item);
                return {Code::DuplicateRequest, "该标识已用于退票"};
            }
        }
    }
    if (disk.revision != m_live.revision || disk.digest != m_live.digest
        || !sameInventory(m_live.trains, disk.trains))
        return {Code::StaleState, "订单版本或库存已变化，请重新加载并确认行程"};
    if (disk.revision == std::numeric_limits<qint64>::max())
        return {Code::InvalidData, "版本已达上限"};

    disk.trainDigest = digest;
    StateData data;
    if (auto result = disk.nextState(data); !result.ok()) return result;
    if (auto result = change(disk, data); !result.ok())
        return result;
    BookingState prepared;
    if (auto result = StateDataStore::prepare(definitions, data, prepared); !result.ok())
        return result;
    prepared.trainDigest = digest;
    if (verify) {
        if (auto result = verify(disk, prepared); !result.ok())
            return result;
    }
    if (auto result = m_store.save(data, original, prepared); !result.ok())
        return result;
    m_live.swap(prepared);
    (void)appendProjection(m_store.m_directory,m_live.journal);
    return {Code::Success, {}};
}

} // namespace rail
