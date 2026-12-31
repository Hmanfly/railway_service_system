// 从真实搜索快照生成请求，提交前必须复核人、票价、站点和各段实际时刻。
#include "JourneyFixtures.h"
using namespace journeyFixture;
class TransferBookingTest : public QObject {
    Q_OBJECT
private slots:
    void atomic_data()
    {
        QTest::addColumn<int>("length");
        QTest::addColumn<int>("people");
        QTest::newRow("pair-single") << 2 << 1;
        QTest::newRow("pair-group") << 2 << 2;
        QTest::newRow("triple") << 3 << 2;
        QTest::newRow("four") << 4 << 2;
    }
    void atomic()
    {
        QFETCH(int,length);
        QFETCH(int,people);
        QTemporaryDir dir;
        installChain(dir,length);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r = trip(app,length,people);
        r.legs[0].selectedSeatIDs = QStringList{"leaf","solo"}.mid(0,people);
        r.legs[1].preference.seatPosition = SeatPosition::Window;
        BookingPreview preview;
        const auto before = inventoryFixture::matrix(app.trainManager());
        QVERIFY(app.bookings().previewBooking(r,preview).ok());
        QCOMPARE(before,inventoryFixture::matrix(app.trainManager()));
        QCOMPARE(preview.legs.first().seatIDs,r.legs.first().selectedSeatIDs);
        Order order,again;
        QVERIFY(app.bookings().createBooking(r,order,&preview).ok());
        QCOMPARE(order.legs.size(),length);
        QCOMPARE(order.expectedLegCount,length);
        QCOMPARE(order.totalAmount,50*length*(length+1)*people);
        QCOMPARE(app.orderCount(),1u);
        QCOMPARE(app.logs().size(),1);
        QVERIFY(app.logs().first().description.contains(QString::number(order.totalAmount)));
        for (const auto &seat : app.bookings().describe(order.legs.at(1)).seats)
            QCOMPARE(seat.position,SeatPosition::Window);
        for (int i=0;i<length;++i) {
            QCOMPARE(order.legs[i].seatIDs.size(),people);
            QCOMPARE(order.legs[i].seatIDs,preview.legs[i].seatIDs);
        }
        auto bytes=fixture::read(dir,"state.json");
        QVERIFY(app.bookings().createBooking(r,again,&preview).ok());
        QCOMPARE(again.orderID,order.orderID);
        QCOMPARE(bytes,fixture::read(dir,"state.json"));
        QCOMPARE(app.revision(),1);
    }
    void keyMismatch_data()
    {
        QTest::addColumn<QString>("kind");
        for (auto name : {"names","phone","route","quote","class","seat","date"}) QTest::newRow(name)<<QString(name);
    }
    void keyMismatch()
    {
        QFETCH(QString,kind);
        QTemporaryDir dir;
        installChain(dir,2);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r = trip(app,2);
        Order o,other;
        QVERIFY(app.bookings().createBooking(r,o).ok());
        if (kind=="names") r.passengerNames[0]="他人";
        if (kind=="phone") r.phoneNumber="13000000001";
        if (kind=="route") r.legs[0].runID="2";
        if (kind=="quote") ++r.selection->itinerary.legs[0].fare;
        if (kind=="class") r.legs[0].preference.seatClass=SeatClass::Business;
        if (kind=="seat") r.legs[0].selectedSeatIDs={"leaf","solo"};
        if (kind=="date") r.legs[0].boardingDate=at(1440).date();
        QCOMPARE(app.bookings().createBooking(r,other).code,Code::DuplicateRequest);
        QVERIFY(other.orderID.isEmpty());
        QCOMPARE(app.revision(),1);
    }
    void conflict_data()
    {
        QTest::addColumn<int>("blocked");
        QTest::newRow("first")<<0;
        QTest::newRow("middle")<<1;
        QTest::newRow("last")<<2;
    }
    void conflict()
    {
        QFETCH(int,blocked);
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r=trip(app,3);
        r.legs[blocked].selectedSeatIDs={"solo","leaf"};
        BookingPreview shown;
        QVERIFY(app.bookings().previewBooking(r,shown).ok());
        waitFixture::buy(app,segment(blocked,"other"));
        const auto before=inventoryFixture::matrix(app.trainManager());
        const auto raw=fixture::read(dir,"state.json");
        Order result;
        auto fail=app.bookings().createBooking(r,result,&shown);
        QVERIFY(!fail.ok() && fail.message.contains("重新选座"));
        QCOMPARE(app.orderCount(),1u);
        QCOMPARE(before,inventoryFixture::matrix(app.trainManager()));
        QCOMPARE(raw,fixture::read(dir,"state.json"));
        r.legs[blocked].selectedSeatIDs.clear();
        QCOMPARE(app.bookings().createBooking(r,result).code,Code::InsufficientSeats);
    }

    void stale_data()
    {
        QTest::addColumn<QString>("field");
        for (auto name : {"price","time","class","delete","min","max","passenger","amount","repeated","direction"})
            QTest::newRow(name) << QString(name);
    }
    void stale()
    {
        QFETCH(QString,field);
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r = trip(app,3);
        BookingPreview shown;
        QVERIFY(app.bookings().previewBooking(r,shown).ok());
        if (field=="price") ++r.selection->itinerary.legs[1].fare;
        if (field=="amount") ++r.selection->groupFare;
        if (field=="time") r.selection->itinerary.legs[1].departureTime = at(5);
        if (field=="class") r.legs[2].preference.seatClass = SeatClass::First;
        if (field=="delete") r.legs.removeLast();
        if (field=="passenger") r.passengerNames[0]="其他姓名";
        if (field=="direction") r.legs[1].toIndex=0;
        if (field=="repeated") r.legs[1]=r.legs[0];
        auto settings = app.settings();
        if (field=="min") settings.minTransferMinutes=21;
        if (field=="max") settings.maxTransfers=1;
        QVERIFY(app.saveSettings(settings).ok());
        Order order;
        QVERIFY(!app.bookings().createBooking(r,order,&shown).ok());
        QCOMPARE(app.orderCount(),0u);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }
};
QTEST_GUILESS_MAIN(TransferBookingTest)
#include "test_transferbooking.moc"
