// 维护运行实例唯一性和插入顺序，显式区分无效编号、重复、未命中和被引用。
#include "managers/TrainManager.h"

#include "managers/SeatAllocator.h"

#include <utility>

namespace rail {
namespace {

using Code = ServiceResult::Code;

auto matchesRun(const QString &runID)
{
    return [runID](const Train &train) { return train.runID == runID; };
}

} // namespace

TrainManager::TrainManager(UsageCheck isInUse) : m_isInUse(std::move(isInUse)) {}

ServiceResult TrainManager::addTrain(const Train &train)
{
    if (train.runID.trimmed().isEmpty())
        return {Code::InvalidID, "运行实例编号不能为空"};
    if (m_trains.find(matchesRun(train.runID)))
        return {Code::DuplicateID, "运行实例编号已存在"};

    m_trains.pushBack(train);
    return {Code::Success, {}};
}

ServiceResult TrainManager::removeTrain(const QString &runID)
{
    if (runID.trimmed().isEmpty())
        return {Code::InvalidID, "运行实例编号不能为空"};

    // 仅对已存在的实例调用外部检查，拒绝时不触碰任何节点。
    const auto matches = matchesRun(runID);
    const auto *stored = m_trains.find(matches);
    if (!stored)
        return {Code::NotFound, "找不到指定运行实例"};
    if (SeatAllocator::hasReservations(*stored) || (m_isInUse && m_isInUse(runID)))
        return {Code::InUse, "该运行实例仍被订单历史或候补引用"};

    m_trains.removeIf(matches);
    return {Code::Success, {}};
}

ServiceResult TrainManager::updateTrain(const Train &train)
{
    if (train.runID.trimmed().isEmpty())
        return {Code::InvalidID, "运行实例编号不能为空"};
    auto *stored = m_trains.find(matchesRun(train.runID));
    if (!stored)
        return {Code::NotFound, "找不到指定运行实例"};

    // 普通编辑不能用先前取得的空闲副本覆盖已经提交的库存。
    if (SeatAllocator::hasReservations(*stored) || SeatAllocator::hasReservations(train)
        || (m_isInUse && m_isInUse(train.runID)))
        return {Code::InUse, "被订单或候补引用的车次不能通过普通编辑替换"};
    *stored = train;
    return {Code::Success, {}};
}

ServiceResult TrainManager::publishInventory(QVector<Train> &snapshot)
{
    // 同一线程内先整体核对，再用 swap 发布，不在两次遍历间调用外部代码。
    if (static_cast<std::size_t>(snapshot.size()) != m_trains.size())
        return {Code::InvalidData, "库存快照车次数量不符"};
    qsizetype index = 0;
    bool matches = true;
    m_trains.forEach([&](const Train &run) {
        const auto &next = snapshot.at(index++);
        if (run.runID != next.runID || run.seats.size() != next.seats.size())
            matches = false;
    });
    if (!matches)
        return {Code::InvalidData, "库存快照与车次定义不一致"};
    index = 0;
    m_trains.forEach([&](Train &run) { run.seats.swap(snapshot[index++].seats); });
    return {Code::Success, {}};
}

std::optional<Train> TrainManager::findTrain(const QString &runID) const
{
    if (const auto *train = m_trains.find(matchesRun(runID)))
        return *train;
    return std::nullopt;
}

QVector<Train> TrainManager::findTrainByNumber(const QString &trainNumber,
                                             const QDate &serviceDate) const
{
    QVector<Train> result;
    if (trainNumber.trimmed().isEmpty() || !serviceDate.isValid())
        return result;

    m_trains.forEach([&](const Train &train) {
        if (train.trainNumber == trainNumber && train.serviceDate == serviceDate)
            result.append(train);
    });
    return result;
}

QVector<Train> TrainManager::getAllTrains() const
{
    QVector<Train> result;
    result.reserve(static_cast<qsizetype>(m_trains.size()));
    m_trains.forEach([&](const Train &train) { result.append(train); });
    return result;
}

std::size_t TrainManager::getTrainCount() const noexcept
{
    return m_trains.size();
}

} // namespace rail
