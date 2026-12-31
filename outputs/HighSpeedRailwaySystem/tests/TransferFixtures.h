// 独立构造带座位与整数分票价的运行实例。时刻偏移以 12 月 20 日 20:00 为基准。
#pragma once
#include "InventoryFixtures.h"
#include "services/TransferSearchService.h"
#include <QTest>

namespace transferFixture {
using namespace rail;
using Code = ServiceResult::Code;
inline QDateTime at(int minutes)
{
    return QDateTime::fromString("2026-12-20T20:00:00+08:00", Qt::ISODate).addSecs(minutes * 60LL);
}
inline QDateTime clockNow() { return at(-1440); }
inline Train train(const QString &id, const QStringList &names, int start, int interval = 30, Money fare = 100)
{
    auto t = inventoryFixture::run(id);
    t.stations.clear();
    t.segmentFares.clear();
    t.trainNumber = "G" + id;
    t.serviceDate = at(start).date();
    for (int i = 0; i < names.size(); ++i) {
        const auto time = at(start + i * interval);
        t.stations.append({names.at(i),time,time});
        if (i) t.segmentFares.append({{SeatClass::Second,fare},{SeatClass::First,200},{SeatClass::Business,500}});
    }
    for (auto &seat : t.seats) seat.occupiedByOrderID.clear();
    if (!SeatAllocator::initializeInventory(t).ok()) qFatal("库存初始化失败");
    return t;
}

inline TrainManager network(const QVector<Train> &runs)
{
    TrainManager manager;
    for (const auto &t : runs) if (!manager.addTrain(t).ok()) qFatal("车次初始化失败");
    return manager;
}

inline TransferSearchQuery query(QString start="A", QString end="D")
{
    TransferSearchQuery q;
    q.startStation = start;
    q.endStation = end;
    q.serviceDate = at(0).date();
    return q;
}

inline TransferSearchResults find(const TrainManager &m, TransferSearchQuery q = query(), SystemSettings settings = {})
{
    TransferSearchResults result;
    const auto check = TransferSearchService(m, settings, clockNow).search(q, result);
    if (!check.ok()) qFatal("%s", qPrintable(check.message));
    return result;
}
} // namespace transferFixture
