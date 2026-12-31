// 查询、购票与历史详情共享的显示格式，金额始终在整数域内处理。
#pragma once
#include "models/Order.h"

namespace rail::ui::ticket {
// 以实际毫秒差显示时长，避免将短等待或跨午夜旅程截成零分钟。
inline QString elapsed(qint64 ms)
{
    const auto minutes = ms / 60000;
    QString value;
    if (minutes >= 60) value += QString("%1 小时 ").arg(minutes / 60);
    if (minutes % 60 || ms == 0) value += QString("%1 分 ").arg(minutes % 60);
    if (ms % 60000) value += QString("%1 秒").arg((ms % 60000) / 1000.0);
    return value.trimmed();
}

inline QString money(Money cents)
{
    return QString("¥%1.%2").arg(cents / 100).arg(cents % 100, 2, 10, QChar('0'));
}

inline QString type(SeatClass value)
{
    switch (value) {
    case SeatClass::Second: return "二等座";
    case SeatClass::First: return "一等座";
    case SeatClass::Business: return "商务座";
    }
    return {};
}

inline QString position(SeatPosition value)
{
    switch (value) {
    case SeatPosition::Aisle: return "靠过道";
    case SeatPosition::Middle: return "中间座";
    case SeatPosition::Window: return "靠窗";
    }
    return {};
}

inline QString status(OrderStatus value)
{
    if (occupiesInventory(value)) return "有效";
    return value == OrderStatus::REFUNDED ? "已退票" : "已取消";
}
} // namespace rail::ui::ticket
