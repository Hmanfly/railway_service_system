// UTC+8 左闭右开，交易事件、乘车批次、候补终态分别入窗。
#include "StatisticsFixtures.h"
using namespace sf;
class FilterTest:public QObject {
    Q_OBJECT
private slots:
    void groups_data() {
        QTest::addColumn<int>("group");
        for (int i:{0,1,2}) QTest::addRow("group%d",i)<<i;
    }
    void groups() {
        QFETCH(int,group);
        Session a;
        a.now=QDateTime::fromString("2026-12-13T16:00:00Z",Qt::ISODate);
        auto o=buy(a.app,path(1,"a",1));
        a.now=a.now.addDays(1);
        release(a.app,o);
        StatisticsResult r;
        StatisticsQuery q;
        q.group=GroupBy(group);
        auto s=a.capture();
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(r.finance.trends.size(),group?1:2);
        QCOMPARE(r.finance.trends.firstKey(),QDate(2026,12,group==2?1:14));
        q.start=QDate(2026,12,15);
        q.end=q.start.addDays(1);
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(*r.finance.net,-10000);
        QVERIFY(!r.finance.balanced);
        QCOMPARE(r.passengers.orders,0);
        q.start=q.start.addDays(-1);
        q.end=q.start.addDays(1);
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(*r.finance.net,10000);
        q.start=q.end;
        QVERIFY(!StatisticsService::calculate(s,q,r).ok());
    }
    void filters() {
        Session a;
        buy(a.app,path(3,"a"));
        buy(a.app,path(1,"b",1));
        auto s=a.capture();
        StatisticsQuery q;
        q.runID="31";
        q.trainNumber="G31";
        q.seatClass=SeatClass::Second;
        q.status=OrderStatus::ACTIVE;
        q.source=OrderSource::Direct;
        q.journey=JourneyKind::Transfer;
        q.start=at(0).date();
        q.end=q.start.addDays(1);
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(r.passengers.orders,0);
        q.basis=DateBasis::Departure;
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(r.passengers.orders,1);
        QCOMPARE(r.passengers.legSeats,6);
        QCOMPARE(r.inventory.runs.size(),1);
        q.seatClass=SeatClass::Business;
        QVERIFY(StatisticsService::calculate(s,q,r).ok());
        QCOMPARE(r.passengers.orders,0);
    }
    void conflict() {
        Session a;
        auto s=a.capture();
        s.runs.first().seats.first().occupiedByOrderID[0]="untracked";
        StatisticsResult r;
        QCOMPARE(StatisticsService::calculate(s,{},r).code,Code::SeatConflict);
    }
    void completion() {
        Session a;
        buy(a.app,path(1,"full",6));
        auto w=join(a.app,path(1,"q"));
        a.now=a.now.addSecs(3600*3);
        QVERIFY(a.app.processWaitlist().ok());
        StatisticsQuery q;
        q.start=stats::day(a.now);
        q.end=q.start.addDays(1);
        q.completedWaits=true;
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(a.capture(),q,r).ok());
        QCOMPARE(r.waits.expired,1);
    }
    void demoClock() {
        auto app=ApplicationController::courseDemo(false);
        StatisticsSnapshot s;
        QVERIFY(app.statisticsSnapshot(s).ok());
        QCOMPARE(stats::day(s.generatedAt),QDate(2026,12,19));
        stats::Overview o;
        QVERIFY(StatisticsService::getOverview(s,o).ok());
        QCOMPARE(o.active,8);
        QCOMPARE(o.todaySold,0);
    }
};
QTEST_GUILESS_MAIN(FilterTest)
#include "test_statisticsfilters.moc"
