// 正式订单的共享校验规则。只使用值对象，不持有管理器和文件。
#pragma once

#include "common/ServiceResult.h"
#include "models/Order.h"
#include "models/Train.h"

namespace rail::orders {
inline constexpr int maxPassengers = 99;

// 单人区间票价与整单金额均以分计，检查加法和乘法溢出。
ServiceResult sumFare(const Train &train, int from, int to, SeatClass type, Money &total);
ServiceResult totalPrice(const QVector<OrderLeg> &legs, int count, Money &total);
bool validIdentifier(const QString &id);
ServiceResult passengers(const QString &phone, const QStringList &names, int count, const QString &key);
ServiceResult validate(const Order &order);
ServiceResult connectStops(const StationStop &arrival, const StationStop &departure);
} // namespace rail::orders
