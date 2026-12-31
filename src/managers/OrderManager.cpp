// 按订单号定位并原位更新，按手机号筛选时保留同一联系人名下的全部记录。
#include "managers/OrderManager.h"

namespace rail {
namespace {

using Code = ServiceResult::Code;

auto matchesOrder(const QString &orderID)
{
    return [orderID](const Order &order) { return order.orderID == orderID; };
}

} // namespace

ServiceResult OrderManager::addOrder(const Order &order)
{
    if (order.orderID.trimmed().isEmpty())
        return {Code::InvalidID, "订单号不能为空"};
    if (m_orders.find(matchesOrder(order.orderID)))
        return {Code::DuplicateID, "订单号已存在"};

    m_orders.pushBack(order);
    return {Code::Success, {}};
}

ServiceResult OrderManager::updateOrder(const Order &order)
{
    if (order.orderID.trimmed().isEmpty())
        return {Code::InvalidID, "订单号不能为空"};
    auto *stored = m_orders.find(matchesOrder(order.orderID));
    if (!stored)
        return {Code::NotFound, "找不到指定订单"};

    // 只替换节点内的值，链接关系、插入顺序和计数不受影响。
    *stored = order;
    return {Code::Success, {}};
}

std::optional<Order> OrderManager::findOrder(const QString &orderID) const
{
    if (const auto *order = m_orders.find(matchesOrder(orderID)))
        return *order;
    return std::nullopt;
}

QVector<Order> OrderManager::findByPhone(const QString &phoneNumber) const
{
    QVector<Order> result;
    if (phoneNumber.trimmed().isEmpty())
        return result;

    m_orders.forEach([&](const Order &order) {
        if (order.phoneNumber == phoneNumber)
            result.append(order);
    });
    return result;
}

QVector<Order> OrderManager::getAllOrders() const
{
    QVector<Order> result;
    result.reserve(static_cast<qsizetype>(m_orders.size()));
    m_orders.forEach([&](const Order &order) { result.append(order); });
    return result;
}

std::size_t OrderManager::getOrderCount() const noexcept
{
    return m_orders.size();
}

} // namespace rail
