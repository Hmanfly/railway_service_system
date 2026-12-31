// 旅客侧精确匹配。空输入不能退化为“查看全部”，姓名仅匹配同一联系号码下的同行订单。
#pragma once
#include "models/Order.h"
#include "models/WaitOrder.h"

namespace rail {
struct PassengerLookup {
    QString phone;
    QString proof;

    bool valid() const {
        if (phone.size() != 11 || proof.trimmed().isEmpty()) return false;
        for (auto ch : phone) if (ch < '0' || ch > '9') return false;
        return true;
    }
    bool matches(const Order &order) const {
        return valid() && phone == order.phoneNumber &&
               (proof == order.orderID || order.passengerNames.contains(proof));
    }
    bool matches(const WaitOrder &wait) const {
        return valid() && phone == wait.phoneNumber &&
               (proof == wait.waitID || wait.passengerNames.contains(proof));
    }
};
}
