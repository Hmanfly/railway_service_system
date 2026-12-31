// 乘车边的派生时间信息，不涉及筛选或换乘策略。
#include "models/GraphEdge.h"

namespace rail {

std::optional<qint64> GraphEdge::durationSeconds() const
{
    if (!departureTime.isValid() || !arrivalTime.isValid() || arrivalTime <= departureTime)
        return std::nullopt;

    // 用包含日期的两个绝对时刻求差，跨午夜和跨多日无需推测是否加 24 小时。
    return departureTime.secsTo(arrivalTime);
}

} // namespace rail
