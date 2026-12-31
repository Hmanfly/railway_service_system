// 独立统计用例，使用临时目录或值快照。
#include "StatisticsFixtures.h"
#include "services/PassengerStatistics.h"
using namespace sf;
class PassengerTest:public QObject {
    Q_OBJECT
private slots:
    void seats_data() {
        QTest::addColumn<int>("n");
        QTest::addColumn<int>("p");
        for (int n:{1,2,3,4}) for (int p:{1,3}) QTest::addRow("%dx%d",n,p)<<n<<p;
    }
    void seats() {
        QFETCH(int,n); QFETCH(int,p);
        Session a;
        buy(a.app,path(n,"a",p));
        auto s=a.capture();
        stats::PassengerStats result;
        QVERIFY(stats::passengers(s,select(s),result).ok());
        QCOMPARE(result.orders,1);
        QCOMPARE(result.people,p);
        QCOMPARE(result.legSeats,p*n);
        QCOMPARE(result.active,1);
        QCOMPARE(result.trains.size(),n);
        QCOMPARE(result.trains.first().runID,QString::number(10*n));
        QCOMPARE(result.ends.first().label,"D");
        QCOMPARE(result.starts.first().value,p);
        QCOMPARE(result.classes.first().value,p*n);
    }
    void ranked() {
        Session a;
        auto old=buy(a.app,path(1,"a",1));
        buy(a.app,path(2,"b",3));
        release(a.app,old);
        auto s=a.capture();
        stats::PassengerStats p;
        QVERIFY(stats::passengers(s,select(s),p).ok());
        QCOMPARE(p.trains.first().runID,"20");
        QCOMPARE(p.activeTrains.size(),2);
        QCOMPARE(p.refunded,1);
        QCOMPARE(p.directSales,2);
    }
};
QTEST_GUILESS_MAIN(PassengerTest)
#include "test_passengerstatistics.moc"
