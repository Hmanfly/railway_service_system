// 同一临时状态执行完整事务链；对比重启前后每张报表及原文件字节。
#include "StatisticsFixtures.h"
#include "infrastructure/StatisticsCsv.h"
using namespace sf;
class AnalyticsIntegration : public QObject {
    Q_OBJECT
    static StatisticsResult report(ApplicationController &app) {
        StatisticsSnapshot snapshot;
        StatisticsResult r;
        auto status=app.statisticsSnapshot(snapshot);
        if (status.ok()) status=StatisticsService::calculate(snapshot,{},r);
        if (!status.ok()) qFatal("%s",qPrintable(status.message));
        return r;
    }
    static QByteArray bytes(const QTemporaryDir &dir) {
        QFile file(dir.filePath("state.json"));
        if (!file.open(QIODevice::ReadOnly)) qFatal("缺少状态");
        return file.readAll();
    }
private slots:
    void fullCycle() {
        Session a;
        auto original=buy(a.app,path(1,"buy",6));
        auto sold=report(a.app);
        QCOMPARE(sold.finance.sales,60000);
        QCOMPARE(sold.inventory.occupied,6);
        auto changed=a.move(original,50,"change");
        auto moved=report(a.app);
        QCOMPARE(moved.finance.payments,18000);
        QCOMPARE(moved.inventory.occupied,6);
        for (const auto &t:moved.inventory.runs) {
            if (t.runID=="10") QCOMPARE(t.occupied,0);
            if (t.runID=="50") QCOMPARE(t.occupied,6);
        }
        join(a.app,path(50,"wait",6));
        QCOMPARE(report(a.app).waits.waiting,1);
        a.now=a.now.addSecs(30);
        release(a.app,changed);
        auto refunded=report(a.app);
        QCOMPARE(refunded.inventory.occupied,0);
        QCOMPARE(*refunded.finance.net,0);
        QVERIFY(a.app.processWaitlist().ok());
        auto state=bytes(a.dir);
        auto logs=a.app.logs();
        auto result=report(a.app);
        QCOMPARE(result.inventory.occupied,6);
        QCOMPARE(result.passengers.active,1);
        QCOMPARE(result.passengers.refunded,1);
        QCOMPARE(result.finance.fulfilled,78000);
        QCOMPARE(result.finance.refunds,78000);
        QVERIFY(result.finance.balanced);
        QCOMPARE(result.waits.fulfilled,1);
        QCOMPARE(*result.waits.meanMinutes,.5);
        QCOMPARE(bytes(a.dir),state);
        QCOMPARE(a.app.logs().size(),logs.size());
        ApplicationController restart(a.dir.path(),[&]{return a.now;});
        restart.initialize();
        auto restored=report(restart);
        for (int i=0;i<5;++i)
            QCOMPARE(StatisticsCsv::encode(result,Report(i)),StatisticsCsv::encode(restored,Report(i)));
        QCOMPARE(bytes(a.dir),state);
        QCOMPARE(restart.logs().size(),logs.size());
    }
};
QTEST_GUILESS_MAIN(AnalyticsIntegration)
#include "test_statisticsintegration.moc"
