// 独立内存夹具。四站、两节二等车厢及一等、商务座，座位 ID 与布局刻意无关。
#pragma once

#include "managers/SeatAllocator.h"
#include "managers/TrainManager.h"
#include "models/Order.h"

namespace inventoryFixture {
using namespace rail;

inline Train run(const QString &id = "run")
{
    Train train;
    train.runID = id;
    train.trainNumber = "G101";
    train.serviceDate = QDate(2026, 12, 20);
    const auto start = QDateTime::fromString("2026-12-20T23:30:00+08:00", Qt::ISODate);
    for (const QString name : {"A", "B", "C", "D"}) {
        const auto arrival = start.addSecs(1200 * train.stations.size());
        train.stations.append({name, arrival, arrival.addSecs(60)});
        if (train.stations.size() > 1)
            train.segmentFares.append({{SeatClass::Second, 100}, {SeatClass::First, 200},
                                        {SeatClass::Business, 300}});
    }
    using Type = SeatClass;
    using Pos = SeatPosition;
    train.seats = {{"solo", 1, 1, "A", Type::Second, Pos::Window, {}},
                   {"pair-left", 1, 2, "C", Type::Second, Pos::Aisle, {}},
                   {"pair-right", 1, 2, "D", Type::Second, Pos::Aisle, {}},
                   {"ocean", 2, 5, "A", Type::Second, Pos::Window, {}},
                   {"stone", 2, 5, "B", Type::Second, Pos::Middle, {}},
                   {"leaf", 2, 5, "C", Type::Second, Pos::Aisle, {}},
                   {"first", 3, 1, "A", Type::First, Pos::Window, {}},
                   {"business", 4, 1, "F", Type::Business, Pos::Window, {}}};
    if (!SeatAllocator::initializeInventory(train).ok())
        qFatal("库存夹具初始化失败");
    return train;
}

inline SeatAllocationPlan plan(int from, int to, QStringList seats, const QString &runID = "run")
{
    return {runID, from, to, SeatClass::Second, static_cast<int>(seats.size()), seats, true, {}};
}

inline Order order(const QString &id, int from, int to, QStringList seats = {"solo"})
{
    Order record;
    record.orderID = id;
    record.ticketCount = static_cast<int>(seats.size());
    const auto type = seats.value(0) == "business" ? SeatClass::Business : SeatClass::Second;
    record.legs.append({"run", from, to, seats, 100, type});
    record.totalAmount = 100 * record.ticketCount;
    record.phoneNumber = "13000000000";
    record.idempotencyKey = "test-" + id;
    record.expectedLegCount = 1;
    record.createTime = record.updatedAt = QDateTime::fromString("2026-12-01T10:00:00Z", Qt::ISODate);
    record.passengerNames.fill("测试乘客", record.ticketCount);
    return record;
}

inline QVector<QStringList> matrix(const TrainManager &manager)
{
    QVector<QStringList> output;
    for (const auto &train : manager.getAllTrains()) {
        for (const auto &seat : train.seats)
            output.append(seat.occupiedByOrderID);
    }
    return output;
}
} // namespace inventoryFixture
