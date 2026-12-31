// 稳定归并仅比较一个排序键。相同键、截断与跨日次序均从车次快照推导。
#include "TransferFixtures.h"
#include "BookingFixtures.h"
using namespace transferFixture;
class TransferSortTest : public QObject {
    Q_OBJECT
private slots:
    void order_data()
    {
        QTest::addColumn<TransferSortMode>("mode");
        QTest::addColumn<QStringList>("order");
        QTest::newRow("arrival") << TransferSortMode::Arrival << QStringList{"G4","G1","G3","G5"};
        QTest::newRow("duration") << TransferSortMode::Duration << QStringList{"G5","G3","G1","G4"};
        QTest::newRow("price") << TransferSortMode::Fare << QStringList{"G1","G5","G4","G3"};
        QTest::newRow("transfers") << TransferSortMode::Transfers << QStringList{"G3","G4","G5","G1"};
    }
    void order()
    {
        QFETCH(TransferSortMode, mode);
        QFETCH(QStringList, order);
        auto m = network({train("1",{"A","B"},40,10,11),train("2",{"B","D"},70,10,20),
                          train("3",{"A","D"},70,25,800),train("4",{"A","D"},0,70,500),
                          train("5",{"A","D"},230,20,90)});
        TransferSearchResults results;
        QVERIFY(TransferSearchService(m,{},clockNow).search(query(),results,mode).ok());
        QStringList ids;
        for (const auto &route : results.routes) ids << route.trainNumbers.first();
        QCOMPARE(ids,order);
    }
    void stable()
    {
        auto m = network({train("9",{"A","D"},200),train("1",{"A","D"},200),train("5",{"A","D"},200)});
        for (auto mode : {TransferSortMode::Arrival, TransferSortMode::Duration, TransferSortMode::Fare,
                          TransferSortMode::Transfers}) {
            TransferSearchResults result;
            QVERIFY(TransferSearchService(m,{},clockNow).search(query(),result,mode).ok());
            QStringList ids;
            for (const auto &r : result.routes) ids << r.trainNumbers.first();
            QCOMPARE(ids,QStringList({"G9","G1","G5"}));
        }
    }
    void precision()
    {
        auto a = train("1",{"A","D"},10);
        a.stations.last().arrivalTime = a.stations.last().arrivalTime.addMSecs(2);
        a.stations.last().departureTime = {};
        auto m = network({a,train("2",{"A","D"},10)});
        TransferSearchResults result;
        QVERIFY(TransferSearchService(m,{},clockNow).search(query(),result,TransferSortMode::Duration).ok());
        QCOMPARE(result.routes.first().trainNumbers.first(),"G2");
    }
    void settingsAndIsolation()
    {
        QTemporaryDir dir;
        auto trains = QVector<Train>{train("1",{"A","B"},0),train("2",{"B","D"},60),train("3",{"A","D"},0)};
        QVERIFY(JsonDataStore(dir.path()).saveTrains(trains).ok());
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto settings = app.settings();
        settings.maxSearchResults = 1;
        QVERIFY(app.saveSettings(settings).ok());
        TransferSearchResults result;
        QVERIFY(app.searchTransfers(query(),result,TransferSortMode::Arrival).ok());
        QVERIFY(result.limitReached);
        QCOMPARE(result.matchCount,2);
        QCOMPARE(result.routes.first().itinerary.transferCount,0);
        settings.maxTransfers = 0;
        QVERIFY(app.saveSettings(settings).ok());
        QVERIFY(app.searchTransfers(query(),result).ok());
        QCOMPARE(result.routes.first().itinerary.transferCount,0);
        QCOMPARE(app.revision(),0);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        QVERIFY(fixture::write(dir,"state.json","bad"));
        QVERIFY(!app.searchTransfers(query(),result).ok());
    }
    void invalid_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto *name : {"blank","same","count","max","min","time","date","limit","seat","sort","fare","group"})
            QTest::newRow(name) << QString(name);
    }
    void invalid()
    {
        QFETCH(QString,kind);
        auto q = query();
        SystemSettings settings;
        auto mode = TransferSortMode::Arrival;
        if (kind=="blank") q.startStation = " ";
        if (kind=="same") q.startStation = " D ";
        if (kind=="count") q.passengerCount = 100;
        if (kind=="max") q.maxTransfers = -1;
        if (kind=="min") q.minTransferMinutes = -1;
        if (kind=="time") q.earliestDeparture = QTime();
        if (kind=="date") q.serviceDate = QDate();
        if (kind=="limit") settings.maxSearchResults = 0;
        if (kind=="seat") q.seatClass = SeatClass(4);
        if (kind=="sort") mode = TransferSortMode(9);
        constexpr auto largest = std::numeric_limits<Money>::max();
        if (kind=="group") q.passengerCount = 2;
        auto m = network({train("1",{"A","B"},0,30,kind=="fare"?largest:kind=="group"?largest/2:200),
                          train("2",{"B","D"},60)});
        TransferSearchResults previous;
        previous.limitReached = true;
        const auto status = TransferSearchService(m,settings,clockNow).search(q,previous,mode);
        QVERIFY(!status.ok());
        QVERIFY(!status.message.isEmpty());
        QVERIFY(previous.limitReached);
    }
};
QTEST_GUILESS_MAIN(TransferSortTest)
#include "test_transfersort.moc"
