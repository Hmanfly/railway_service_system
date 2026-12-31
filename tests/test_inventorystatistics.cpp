// 独立统计用例，使用临时目录或值快照。
#include "StatisticsFixtures.h"
#include "services/InventoryStatistics.h"
using namespace sf;
class InventoryStatsTest : public QObject {
    Q_OBJECT
private slots:
    void occupancy_data() {
        QTest::addColumn<int>("n");
        for (int n:{0,1,6}) QTest::addRow("%d",n)<<n;
    }
    void occupancy() {
        QFETCH(int,n);
        Session a;
        StatisticsQuery q;
        q.runID="10";
        q.seatClass=SeatClass::Second;
        Order o;
        if (n) o=buy(a.app,path(1,"a",n));
        stats::InventoryStats out;
        QVERIFY(stats::inventory(a.capture(),q,{},out).ok());
        QCOMPARE(out.cells,6);
        QCOMPARE(out.occupied,n);
        QCOMPARE(out.through,6-n);
        q.seatClass=SeatClass::First;
        QVERIFY(stats::inventory(a.capture(),q,{},out).ok());
        QCOMPARE(out.occupied,0);
        if (n) {
            release(a.app,o);
            q.seatClass.reset();
            QVERIFY(stats::inventory(a.capture(),q,{},out).ok());
            QCOMPARE(out.through,out.seats);
        }
    }
    void weighting() {
        auto small=train("1",{"A","B"},0);
        small.seats.resize(1);
        small.seats[0].occupiedByOrderID[0]="order";
        auto big=train("2",{"A","B","C"},0);
        StatisticsSnapshot s;
        s.runs={small,big};
        stats::InventoryStats i;
        QVERIFY(stats::inventory(s,{}, {},i).ok());
        QCOMPARE(i.occupied,1);
        QCOMPARE(i.cells,1+2*big.seats.size());
        QCOMPARE(i.busiest.first().runID,"1");
    }
    void continuity() {
        auto run=train("1",{"A","B","C"},0);
        run.seats.resize(2);
        run.seats[0].occupiedByOrderID[0]="x";
        run.seats[1].occupiedByOrderID[1]="y";
        StatisticsSnapshot s;
        s.runs={run};
        stats::InventoryStats i;
        QVERIFY(stats::inventory(s,{}, {},i).ok());
        QCOMPARE(i.through,0);
        for (const auto &part:i.runs.first().intervals) QCOMPARE(part.available(),1);
        s.runs.first().seats[0].occupiedByOrderID[1]="z";
        QVERIFY(stats::inventory(s,{}, {},i).ok());
        QCOMPARE(i.occupied,3);
    }
    void empty() {
        stats::InventoryStats i;
        QVERIFY(stats::inventory({}, {}, {},i).ok());
        QVERIFY(i.runs.isEmpty());
        auto t=train("10",{"A","B"},0);
        t.seats.clear();
        StatisticsSnapshot s;
        s.runs={t};
        QVERIFY(stats::inventory(s,{}, {},i).ok());
        QCOMPARE(i.cells,0);
        QVERIFY(i.busiest.isEmpty());
    }
};
QTEST_GUILESS_MAIN(InventoryStatsTest)
#include "test_inventorystatistics.moc"
