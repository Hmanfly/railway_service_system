// 可控业务时钟与独立状态目录，值快照可用于测试异常变体。
#pragma once
#include "ChangeFixtures.h"
#include "services/StatisticsService.h"
namespace sf {
using namespace changeFixture;
struct Session {
    QTemporaryDir dir;
    QDateTime now=clockNow().addDays(-6);
    ApplicationController app{dir.path(),[this]{return now;}};
    Session() { installNetwork(dir); app.initialize(); }
    StatisticsSnapshot capture() {
        StatisticsSnapshot s;
        if (!app.statisticsSnapshot(s).ok()) qFatal("快照失败");
        return s;
    }
    Order move(const Order &o,int to,QString key) {
        auto r=change(o,to,key);
        ChangePreview p;
        ChangeRecord c;
        if (!app.changes().previewChange(r,p).ok() || !app.changes().changeOrder(r,p,c).ok()) qFatal("改签失败");
        return *app.bookings().findBooking(o.orderID);
    }
};
inline stats::Selection select(const StatisticsSnapshot &s,StatisticsQuery q={})
{
    stats::Selection sel;
    sel.query=q;
    auto status=sel.index(s);
    if (!status.ok()) qFatal("%s",qPrintable(status.message));
    return sel;
}
}
