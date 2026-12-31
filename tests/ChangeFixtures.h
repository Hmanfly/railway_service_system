// 并行可选路径只写入一次性临时目录，所有占座均由真实购票产生。
#pragma once
#include "JourneyFixtures.h"
#include "TransactionFiles.h"
namespace changeFixture {
using namespace journeyFixture;
using waitFixture::buy;
using waitFixture::release;
using waitFixture::join;
using bookingFixture::state;
using bookingFixture::replace;
using inventoryFixture::matrix;
inline void installNetwork(const QTemporaryDir &dir)
{
    QVector<Train> runs;
    // 每条路径都有独立中间站和车次号，长度 n 的第 j 趟 ID 为 n*10+j。
    for (int n=1;n<=4;++n) {
        QString from="A";
        for (int j=0;j<n;++j) {
            auto to=j==n-1?QString("D"):QString("X%1-%2").arg(n).arg(j);
            runs.append(train(QString::number(n*10+j),{from,to},180+50*j,30,10000/n));
            from=to;
        }
    }
    for (int i=0;i<4;++i)
        runs.append(train(QString::number(50+i),{"A","D"},i==3?1500:90+i*10,30,1000*QList<int>{13,11,15,10}.at(i)));
    runs.append(train("60",{"A","B","C","D"},60,30));
    runs.append(train("61",{"B","D"},120,30));
    runs.append(train("62",{"A","C"},30,30));
    runs.append(train("63",{"B","C"},130,30));
    if (!JsonDataStore(dir.path()).saveTrains(runs).ok()) qFatal("网络安装失败");
}
inline BookingRequest path(int n,QString key,int people=2)
{
    auto r=bookingFixture::request(key,people);
    r.legs.clear();
    for (int j=0;j<(n<=4?n:1);++j) {
        const int id=n<=4?n*10+j:n;
        r.legs.append({QString::number(id),0,1,at(id==53?1500:180+50*j).date(),{}});
    }
    return r;
}
inline ChangeRequest change(const Order &order,int n,QString key="change")
{
    auto r=path(n,key,order.ticketCount);
    r.phoneNumber=order.phoneNumber;
    r.passengerNames=order.passengerNames;
    return {order.orderID,r};
}
}
