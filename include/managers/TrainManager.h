// 按运行实例编号管理车次。外部只能取得值快照，不能访问链表节点。
#pragma once

#include "common/ServiceResult.h"
#include "models/Train.h"
#include "structures/SinglyLinkedList.h"

#include <cstddef>
#include <functional>
#include <optional>

namespace rail {

class TrainManager {
public:
    using UsageCheck = std::function<bool(const QString &runID)>;

    // 独立车次集合可不传回调。接入订单和候补后，由组装层注入实时引用检查。
    explicit TrainManager(UsageCheck isInUse = {});

    [[nodiscard]] ServiceResult addTrain(const Train &train);
    [[nodiscard]] ServiceResult removeTrain(const QString &runID);

    // 以传入记录的 runID 定位，整条替换原值。不能通过更新插入新记录或修改主键。
    [[nodiscard]] ServiceResult updateTrain(const Train &train);

    // 单条未命中返回 nullopt。车次号和始发日不是主键，按插入顺序返回全部命中项。
    [[nodiscard]] std::optional<Train> findTrain(const QString &runID) const;
    [[nodiscard]] QVector<Train> findTrainByNumber(const QString &trainNumber,
                                                 const QDate &serviceDate) const;
    [[nodiscard]] QVector<Train> getAllTrains() const;
    [[nodiscard]] std::size_t getTrainCount() const noexcept;

private:
    // 仅库存模块可发布整批校验过的快照。保留节点、车次顺序与原有引用检查。
    friend class SeatAllocator;
    friend class InventoryRecoveryService;
    [[nodiscard]] ServiceResult publishInventory(QVector<Train> &snapshot);

    SinglyLinkedList<Train> m_trains;
    UsageCheck m_isInUse;
};

} // namespace rail
