// 复用正式库存接口生成局部占用，证明换乘结果是完整区间的即时快照。
#include "TransferFixtures.h"
#include "WaitFixtures.h"
using namespace transferFixture;
namespace {
SeatAllocationPlan full(const QString &runID)
{
    return inventoryFixture::plan(0,1,{"solo","pair-left","pair-right","ocean","stone","leaf"},runID);
}
}
class TransferInventoryTest : public QObject {
    Q_OBJECT
private slots:
    void perLeg_data()
    {
        QTest::addColumn<QString>("blocked");
        QTest::addColumn<int>("people");
        QTest::addColumn<int>("count");
        QTest::newRow("all-open") << QString() << 6 << 1;
        QTest::newRow("first-full") << QString("1") << 1 << 0;
        QTest::newRow("second-full") << QString("2") << 1 << 0;
        QTest::newRow("group-too-large") << QString() << 7 << 0;
    }
    void perLeg()
    {
        QFETCH(QString, blocked);
        QFETCH(int, people);
        QFETCH(int, count);
        auto m = network({train("1",{"A","B"},0),train("2",{"B","D"},60)});
        if (!blocked.isEmpty()) QVERIFY(SeatAllocator::reserveSeats(m,{full(blocked)},"sold").ok());
        auto before = inventoryFixture::matrix(m);
        auto q = query();
        q.passengerCount = people;
        auto result = find(m,q);
        QCOMPARE(result.routes.size(),count);
        if (count) QCOMPARE(result.routes.first().itinerary.availableSeatsByLeg,QVector<int>({6,6}));
        QCOMPARE(inventoryFixture::matrix(m),before);
    }
    void classAndRefresh()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"B","D"},60)});
        const TransferSearchService service(m,{},clockNow);
        TransferSearchResults result;
        auto q = query();
        q.seatClass = SeatClass::First;
        QVERIFY(service.search(q,result).ok());
        QCOMPARE(result.routes.size(),1);
        QCOMPARE(result.routes.first().itinerary.totalFare,400);
        SeatAllocationPlan sold{"2",0,1,SeatClass::First,1,{"first"},true,{}};
        QVERIFY(SeatAllocator::reserveSeats(m,{sold},"sold").ok());
        QVERIFY(service.search(q,result).ok());
        QVERIFY(result.routes.isEmpty());
        QCOMPARE(find(m).routes.size(),1);
        QVERIFY(SeatAllocator::releaseSeats(m,{sold},"sold").ok());
        QVERIFY(service.search(q,result).ok());
        QCOMPARE(result.routes.size(),1);
    }
    void noStitchedSeats()
    {
        auto m = network({train("1",{"A","B","D"},0)});
        auto first = inventoryFixture::plan(0,1,{"solo","ocean","leaf"},"1");
        auto last = inventoryFixture::plan(1,2,{"pair-left","pair-right","stone"},"1");
        QVERIFY(SeatAllocator::reserveSeats(m,{first},"X").ok());
        QVERIFY(SeatAllocator::reserveSeats(m,{last},"Y").ok());
        QVERIFY(find(m).routes.isEmpty());
        auto partial = find(m,query("A","B"));
        QCOMPARE(partial.routes.first().itinerary.availableSeatsByLeg,QVector<int>({3}));
    }
    void invalidInventory()
    {
        auto t = train("1",{"A","D"},0);
        t.seats.first().occupiedByOrderID.clear();
        auto m = network({t});
        TransferSearchResults out;
        QCOMPARE(TransferSearchService(m,{},clockNow).search(query(),out).code,Code::InventoryUnavailable);
    }
    void afterBookingAndRefund()
    {
        QTemporaryDir dir;
        bookingFixture::install(dir);
        ApplicationController app(dir.path(), bookingFixture::now);
        app.initialize();
        const TransferSearchService service(app.trainManager(),{},clockNow);
        TransferSearchResults out;
        auto q = query();
        q.maxTransfers = 0;
        QVERIFY(service.search(q,out).ok());
        QCOMPARE(out.routes.size(),2);
        auto order = waitFixture::buy(app,bookingFixture::request("full",6));
        QVERIFY(service.search(q,out).ok());
        QCOMPARE(out.routes.size(),1);
        QCOMPARE(out.routes.first().itinerary.legs.first().trainRunID,"next");
        waitFixture::release(app,order);
        const auto raw = fixture::read(dir,"state.json");
        QVERIFY(service.search(q,out).ok());
        QCOMPARE(out.routes.size(),2);
        QCOMPARE(fixture::read(dir,"state.json"),raw);
        QCOMPARE(app.pendingCount(),1);
    }
};
QTEST_GUILESS_MAIN(TransferInventoryTest)
#include "test_transferinventory.moc"
