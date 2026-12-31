// 日期以首段实际站点为准，换乘比较完整的带偏移时间，测试到毫秒。
#include "TransferFixtures.h"
using namespace transferFixture;
class TransferTimeTest : public QObject {
    Q_OBJECT
private slots:
    void interval_data()
    {
        QTest::addColumn<int>("minutes");
        QTest::addColumn<int>("extraMs");
        QTest::addColumn<int>("minimum");
        QTest::addColumn<bool>("ok");
        QTest::newRow("too-short") << 14 << 0 << 15 << false;
        QTest::newRow("one-ms-short") << 15 << -1 << 15 << false;
        QTest::newRow("exact") << 15 << 0 << 15 << true;
        QTest::newRow("zero") << 0 << 0 << 0 << true;
        QTest::newRow("negative") << 0 << -1 << 0 << false;
        QTest::newRow("large-minimum") << 60 << 0 << std::numeric_limits<int>::max() << false;
    }
    void interval()
    {
        QFETCH(int, minutes);
        QFETCH(int, extraMs);
        QFETCH(int, minimum);
        QFETCH(bool, ok);
        auto next = train("2",{"B","D"},30+minutes);
        next.stations[0].departureTime = next.stations[0].departureTime.addMSecs(extraMs);
        next.stations[0].arrivalTime = {};
        auto m = network({train("1",{"A","B"},0),next});
        auto q = query();
        q.minTransferMinutes = minimum;
        QCOMPARE(find(m,q).routes.size(),int(ok));
    }
    void midnight()
    {
        auto m = network({train("1",{"A","B"},210),train("2",{"B","D"},255)});
        const auto result = find(m);
        QCOMPARE(result.routes.size(),1);
        const auto &trip = result.routes.first().itinerary;
        QCOMPARE(trip.legs.first().departureTime,at(210));
        QCOMPARE(trip.legs.last().arrivalTime.date(),QDate(2026,12,21));
        QCOMPARE(trip.totalDurationSeconds,75*60);
    }
    void multiNextDay()
    {
        auto m = network({train("1",{"A","B"},180),train("2",{"B","C"},280),train("3",{"C","D"},1800)});
        SystemSettings settings;
        settings.maxWaitMinutes = 5;
        settings.minTransferMinutes = 70;
        auto result = find(m,query(),settings);
        QCOMPARE(result.routes.size(),1);
        QCOMPARE(result.routes.first().itinerary.totalDurationSeconds,1650*60);
        ++settings.minTransferMinutes;
        QVERIFY(find(m,query(),settings).routes.isEmpty());
    }
    void actualDay()
    {
        auto m = network({train("1",{"A","B","D"},220)});
        auto q = query("B","D");
        QVERIFY(find(m,q).routes.isEmpty());
        q.serviceDate = at(250).date();
        q.earliestDeparture = QTime(0,10);
        QCOMPARE(find(m,q).routes.size(),1);
        q.earliestDeparture = QTime(0,10,0,1);
        QVERIFY(find(m,q).routes.isEmpty());
    }
    void offset()
    {
        auto t = train("2",{"B","D"},45);
        for (auto &s : t.stations) {
            s.arrivalTime = s.arrivalTime.toUTC();
            s.departureTime = s.departureTime.toUTC();
        }
        t.serviceDate = t.stations.first().departureTime.date();
        auto m = network({train("1",{"A","B"},0),t});
        const auto result = find(m);
        QCOMPARE(result.routes.size(),1);
        QCOMPARE(result.routes.first().itinerary.totalDurationSeconds,4500);
    }
};
QTEST_APPLESS_MAIN(TransferTimeTest)
#include "test_transfertime.moc"
