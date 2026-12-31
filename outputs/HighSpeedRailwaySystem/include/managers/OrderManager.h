// 维护正式订单的唯一编号和历史记录，只返回实体副本。
#pragma once

#include "common/ServiceResult.h"
#include "models/Order.h"
#include "structures/SinglyLinkedList.h"

#include <cstddef>
#include <optional>

namespace rail {

class OrderManager {
public:
    [[nodiscard]] ServiceResult addOrder(const Order &order);

    // 用传入记录的 orderID 匹配并整条替换，未命中时不创建记录。历史订单不删除。
    [[nodiscard]] ServiceResult updateOrder(const Order &order);

    // 未命中返回 nullopt。批量查询按原插入顺序，包含所有状态。
    [[nodiscard]] std::optional<Order> findOrder(const QString &orderID) const;
    [[nodiscard]] QVector<Order> findByPhone(const QString &phoneNumber) const;
    [[nodiscard]] QVector<Order> getAllOrders() const;
    [[nodiscard]] std::size_t getOrderCount() const noexcept;

private:
    SinglyLinkedList<Order> m_orders;
};

} // namespace rail
