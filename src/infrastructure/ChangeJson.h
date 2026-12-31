// 订单文件 v4 改签记录的严格读写边界。
#pragma once
#include "models/Order.h"
#include <QJsonArray>
namespace rail::json {
QJsonArray encodeHistory(const Order &order);
bool decodeHistory(const QJsonValue &value,Order &order);
}
