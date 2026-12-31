// 从有效正式订单在临时车次集合上重建库存。无文件读写，不接收候补记录。
#pragma once

#include "managers/TrainManager.h"
#include "models/Order.h"

namespace rail {

class InventoryRecoveryService final {
public:
    // 以订单全集为依据，空集合表示确认无有效订单。任何一段失败均保留整个管理器原状。
    [[nodiscard]] static ServiceResult recover(TrainManager &manager, const QVector<Order> &orders);
};

} // namespace rail
