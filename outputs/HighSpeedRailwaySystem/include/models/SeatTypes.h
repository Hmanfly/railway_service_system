// 统一座位属性和票价单位，供时刻表、偏好、订单及行程共用。
#pragma once

#include <QtGlobal>

namespace rail {

enum class SeatClass { Second, First, Business };
enum class SeatPosition { Window, Aisle, Middle };

// 金额使用有符号整数分。改签差价可以为负，累计时不引入浮点舍入。
using Money = qint64;

} // namespace rail
