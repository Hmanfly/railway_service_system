// 仅在临时目录生成独立运行实例，每段时间跨 30 分钟，换乘预留 20 分钟。
#pragma once
#include "TransferFixtures.h"
#include "WaitFixtures.h"
#include "services/JourneyRequest.h"

namespace journeyFixture {
using namespace transferFixture;
inline void installChain(const QTemporaryDir &dir, int length)
{
    QVector<Train> runs;
    for (int i=0; i<length; ++i)
        runs.append(train(QString::number(i+1),{QString::number(i),QString::number(i+1)},180+50*i,30,100*(i+1)));
    if (!JsonDataStore(dir.path()).saveTrains(runs).ok()) qFatal("车次夹具写入失败");
}
inline BookingRequest trip(ApplicationController &app, int length, int people=2, const QString &key="multi")
{
    auto q = query("0",QString::number(length));
    q.passengerCount = people;
    q.mode = TransferMode::IncludeWaitlist;
    TransferSearchResults results;
    if (!app.searchTransfers(q,results).ok() || results.routes.isEmpty()) qFatal("未找到测试线路");
    auto r = journey::fromRoute(results.routes.first(),key);
    auto users = bookingFixture::request(key,people);
    r.phoneNumber = users.phoneNumber;
    r.passengerNames = users.passengerNames;
    return r;
}
inline BookingRequest segment(int index, const QString &key, int people=6)
{
    auto r = bookingFixture::request(key,people);
    r.legs = {{QString::number(index+1),0,1,at(180+50*index).date(),{}}};
    return r;
}
} // namespace journeyFixture
