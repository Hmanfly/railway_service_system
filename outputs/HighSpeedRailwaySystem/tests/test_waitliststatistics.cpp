// 独立统计用例，使用临时目录或值快照。
#include "StatisticsFixtures.h"
#include "services/WaitlistStatistics.h"
using namespace sf;
class WaitStatsTest:public QObject {
    Q_OBJECT
private slots:
    void states_data() {
        QTest::addColumn<int>("kind");
        for (int i=0;i<5;++i) QTest::addRow("state%d",i)<<i;
    }
    void states() {
        QFETCH(int,kind);
        Session a;
        buy(a.app,path(1,"full",6));
        join(a.app,path(1,"queue"));
        auto s=a.capture();
        auto &w=s.waits.first();
        w.updatedAt=a.now.addSecs(900);
        w.status=WaitStatus(kind);
        w.bypassCount=2;
        w.attemptCount=3;
        stats::WaitStats result;
        QVERIFY(stats::waits(s,{},result).ok());
        QCOMPARE(result.total,1);
        QCOMPARE(result.records[kind].size(),1);
        QCOMPARE(result.closedSuccess.has_value(),kind!=0);
        QCOMPARE(result.meanMinutes.has_value(),kind==1);
        QCOMPARE(*result.meanBypass,2.);
        QCOMPARE(result.maxBypass,2);
        QCOMPARE(result.bypassed,1);
        QCOMPARE(result.attemptCounts.value(3),1);
    }
    void fulfillment() {
        Session a;
        auto o=buy(a.app,path(2,"full",6));
        join(a.app,path(2,"first",6));
        join(a.app,path(2,"second",6));
        a.now=a.now.addSecs(210);
        release(a.app,o);
        QVERIFY(a.app.processWaitlist().ok());
        auto s=a.capture();
        stats::WaitStats w;
        QVERIFY(stats::waits(s,{},w).ok());
        QCOMPARE(w.multiFulfilled,1);
        QCOMPARE(w.multi,2);
        QCOMPARE(*w.meanMinutes,3.5);
        QCOMPARE(*w.maxMinutes,3.5);
        QCOMPARE(*w.closedSuccess,1.);
        QCOMPARE(*w.success,0.5);
        QCOMPARE(w.waiting,1);
        for (auto &row:s.waits) if (row.status==WaitStatus::FULFILLED) row.updatedAt={};
        QVERIFY(stats::waits(s,{},w).ok());
        QVERIFY(!w.meanMinutes && w.missingTimes==1);
    }
    void incompleteTime() {
        Session a;
        buy(a.app,path(1,"full",6));
        join(a.app,path(1,"queue"));
        auto s=a.capture();
        s.waits.first().createTime={};
        stats::WaitStats w;
        QVERIFY(stats::waits(s,{},w).ok());
        QCOMPARE(w.waiting,1);
        QCOMPARE(w.missingTimes,1);
        QCOMPARE(w.ages[0],0);
    }
    void empty() {
        stats::WaitStats w;
        QVERIFY(stats::waits({}, {},w).ok());
        QVERIFY(!w.success && !w.closedSuccess && !w.meanAttempts);
    }
};
QTEST_GUILESS_MAIN(WaitStatsTest)
#include "test_waitliststatistics.moc"
