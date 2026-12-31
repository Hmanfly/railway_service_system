// 通过正式购票制造短缺。目录由各用例独占，时间固定，所有值来自同一套服务。
#pragma once
#include "RefundFixtures.h"

namespace waitFixture {
using namespace refundFixture;

inline WaitOrder join(ApplicationController &app, const BookingRequest &input = request("waiting", 2))
{
    WaitOrder w;
    auto result = app.waitlist().createWaitOrder(input, w);
    if (!result.ok()) qFatal("%s", qPrintable(result.message));
    return w;
}

inline RefundResult release(ApplicationController &app, const Order &order)
{
    RefundResult out;
    auto result = app.refunds().refundOrder(refund(order, "return-" + order.orderID), out);
    if (!result.ok()) qFatal("%s", qPrintable(result.message));
    return out;
}

inline WaitOrder pending(ApplicationController &app, int count = 2)
{
    const auto old = buy(app, request("all", 6));
    const auto w = join(app, request("wait", count));
    release(app, old);
    return w;
}

inline void stripActivity(QJsonObject &root)
{
    for (auto field : {"waitOrders", "nextWaitSequence", "pendingInventoryEvents", "processedInventoryEventIDs", "operationLogs"})
        root.remove(field);
    QJsonArray entries;
    for (const auto &item:root["orders"].toArray()) {
        auto entry=item.toObject();
        entry.remove("changeHistory");
        entries.append(entry);
    }
    root["orders"]=entries;
    root["schemaVersion"] = 2;
}
} // namespace waitFixture
