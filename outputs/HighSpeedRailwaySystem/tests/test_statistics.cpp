// 快照生命周期、文件保护与来源判定。
#include "ChangeFixtures.h"
#include "services/StatisticsService.h"
using namespace changeFixture;
class StatisticsTest : public QObject {
    Q_OBJECT
private slots:
    void consistentSnapshot()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto ticket=buy(app,path(1,"a"));
        auto bytes=fixture::read(dir,"state.json");
        StatisticsSnapshot s;
        QVERIFY(app.statisticsSnapshot(s).ok());
        QCOMPARE(s.revision,1);
        QCOMPARE(s.generatedAt,clockNow());
        QCOMPARE(fixture::read(dir,"state.json"),bytes);
        release(app,ticket);
        QCOMPARE(s.orders.first().status,OrderStatus::ACTIVE);
        stats::Selection selected;
        QVERIFY(selected.index(s).ok());
        QCOMPARE(selected.sources.value(ticket.orderID),OrderSource::Direct);
    }
    void invalidFile()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        buy(app,path(1,"a"));
        fixture::write(dir,"state.json","{");
        StatisticsSnapshot s;
        QVERIFY(!app.statisticsSnapshot(s).ok());
    }
};
QTEST_GUILESS_MAIN(StatisticsTest)
#include "test_statistics.moc"
