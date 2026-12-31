// 描述选座约束，未指定位置或车厢表示不限。
#pragma once

#include "models/SeatTypes.h"

#include <optional>

namespace rail {

struct SeatPreference {
    SeatClass seatClass = SeatClass::Second;
    std::optional<SeatPosition> seatPosition;
    std::optional<int> preferredCarriage;
    bool allowFallback = false; // 仅可放宽位置或车厢，不能降低席别。
};

} // namespace rail
