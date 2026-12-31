// 在独立目录中生成已成交的真实业务夹具，不绕过购票和序号机制。
#pragma once
#include "BookingFixtures.h"
#include <QJsonArray>

namespace refundFixture {
using namespace bookingFixture;

inline Order buy(ApplicationController &app, const BookingRequest &input = request())
{
    Order order;
    const auto result = app.bookings().createBooking(input, order);
    if (!result.ok())
        qFatal("%s", qPrintable(result.message));
    return order;
}

inline RefundRequest refund(const Order &order, const QString &key = "refund-1")
{
    return {order.orderID, order.phoneNumber, key};
}

inline QJsonObject legacy(const QTemporaryDir &dir, const QString &status = "ACTIVE")
{
    auto root = state(dir);
    auto entry = root["orders"].toArray().first().toObject();
    entry.remove("changeHistory");
    entry.remove("refund");
    entry["status"] = status;
    root["orders"] = QJsonArray{entry};
    root["schemaVersion"] = 1;
    for (auto field : {"waitOrders", "nextWaitSequence", "pendingInventoryEvents", "processedInventoryEventIDs", "operationLogs"})
        root.remove(field);
    return root;
}
} // namespace refundFixture
