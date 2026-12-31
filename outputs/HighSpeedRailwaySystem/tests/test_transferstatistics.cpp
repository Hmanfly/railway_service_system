// 独立统计用例，使用临时目录或值快照。
#include "StatisticsFixtures.h"
#include "services/TransferStatistics.h"
using namespace sf;
class TransferStatsTest:public QObject {
    Q_OBJECT
private slots:
    void duration_data() {
        QTest::addColumn<int>("n");
        for (int i=1;i<=4;++i) QTest::addRow("%d",i)<<i;
    }
    void duration() {
        QFETCH(int,n);
        Session a;
        auto o=buy(a.app,path(n,"old",3));
        auto s=a.capture();
        stats::PassengerStats p;
        QVERIFY(stats::transfers(s,select(s),p).ok());
        QCOMPARE(*p.current.meanMinutes,50.*n-20);
        QCOMPARE(*p.current.meanTransfers,double(n-1));
        QCOMPARE(p.current.counts[n-1],1);
        if (n>1) {
            QCOMPARE(*p.current.meanWaitMinutes,20.);
            QCOMPARE(*p.current.meanFare,o.totalAmount);
        } else QVERIFY(!p.current.meanWaitMinutes);
    }
    void changed() {
        Session a;
        a.move(buy(a.app,path(4,"a")),1,"b");
        auto s=a.capture();
        stats::PassengerStats p;
        QVERIFY(stats::transfers(s,select(s),p).ok());
        QCOMPARE(p.current.counts[0],1);
        QCOMPARE(p.original.counts[3],1);
        QCOMPARE(*p.original.meanMinutes,180.);
    }
};
QTEST_GUILESS_MAIN(TransferStatsTest)
#include "test_transferstatistics.moc"
