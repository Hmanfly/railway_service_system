// 跨重启比较完整占用矩阵和乘客下标，确保恢复、退票、候补兑现共用同一份库存。
#include "JourneyFixtures.h"
#include <QJsonArray>
using namespace journeyFixture;
using waitFixture::buy;
using waitFixture::join;
using waitFixture::release;

class JourneyRecoveryTest final : public QObject {
    Q_OBJECT
private slots:
    void restartAndRefund()
    {
        QTemporaryDir dir;
        installChain(dir,4);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        const auto other=buy(app,segment(1,"other",1));
        const auto separate=inventoryFixture::matrix(app.trainManager());
        auto request=trip(app,4);
        request.legs[2].selectedSeatIDs={"leaf","solo"};
        const auto o=buy(app,request);
        const auto purchased=inventoryFixture::matrix(app.trainManager());
        ApplicationController second(dir.path(),clockNow);
        second.initialize();
        QVERIFY(second.trainStatus().ok());
        QCOMPARE(inventoryFixture::matrix(second.trainManager()),purchased);
        const auto loaded=second.bookings().findBooking(o.orderID).value();
        QCOMPARE(loaded.passengerNames,request.passengerNames);
        QCOMPARE(loaded.expectedLegCount,4);
        for (int i=0;i<4;++i) {
            QCOMPARE(loaded.legs[i].runID,o.legs[i].runID);
            QCOMPARE(loaded.legs[i].seatIDs,o.legs[i].seatIDs);
        }
        release(second,loaded);
        QCOMPARE(inventoryFixture::matrix(second.trainManager()),separate);
        const auto state=bookingFixture::state(dir);
        QCOMPARE(state["schemaVersion"].toInt(),4);
        const auto events=state["pendingInventoryEvents"].toArray();
        QCOMPARE(events.size(),1);
        const auto intervals=events.first().toObject()["intervals"].toArray();
        QCOMPARE(intervals.size(),4);
        for (int i=0;i<4;++i) QCOMPARE(intervals[i].toObject()["runID"].toString(),o.legs[i].runID);
        ApplicationController third(dir.path(),clockNow);
        third.initialize();
        QCOMPARE(third.pendingCount(),0);
        QCOMPARE(third.bookings().findBooking(o.orderID)->status,OrderStatus::REFUNDED);
        QCOMPARE(third.bookings().findBooking(other.orderID)->status,other.status);
        QCOMPARE(inventoryFixture::matrix(third.trainManager()),separate);
    }

    void linkedRelease()
    {
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        const auto full=buy(app,trip(app,3,6,"full"));
        const auto first=join(app,trip(app,3,2,"wait1"));
        const auto second=join(app,trip(app,3,4,"wait2"));
        ApplicationController middle(dir.path(),clockNow);
        middle.initialize();
        const auto queue=middle.waitlist().getWaitingList();
        QCOMPARE(queue.size(),2);
        QCOMPARE(queue.first().waitID,first.waitID);
        QCOMPARE(queue.last().waitID,second.waitID);
        release(middle,full);
        QCOMPARE(middle.pendingCount(),1);
        ApplicationController next(dir.path(),clockNow);
        next.initialize();
        QCOMPARE(next.orderCount(),3u);
        QCOMPARE(next.pendingCount(),0);
        QVERIFY(next.waitlist().getWaitingList().isEmpty());
        for (auto w:{first,second}) {
            const auto id=next.waitlist().findWaitOrder(w.waitID)->fulfilledOrderID;
            QVERIFY(!id.isEmpty());
            const auto issued=next.bookings().findBooking(id).value();
            QCOMPARE(issued.legs.size(),3);
            QCOMPARE(issued.passengerNames,w.passengerNames);
        }
        const auto bytes=fixture::read(dir,"state.json");
        ApplicationController finalRun(dir.path(),clockNow);
        finalRun.initialize();
        QCOMPARE(finalRun.logs(OperationType::Fulfilled).size(),2);
        QCOMPARE(finalRun.logs(OperationType::EventProcessed).size(),1);
        QCOMPARE(inventoryFixture::matrix(next.trainManager()),inventoryFixture::matrix(finalRun.trainManager()));
        QCOMPARE(bytes,fixture::read(dir,"state.json"));
    }

    void damage()
    {
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        buy(app,trip(app,3));
        auto root=bookingFixture::state(dir);
        auto order=root["orders"].toArray().first().toObject();
        auto legs=order["legs"].toArray();
        legs.removeAt(1);
        order["legs"]=legs;
        root["orders"]=QJsonArray{order};
        QVERIFY(bookingFixture::replace(dir,root));
        const auto bytes=fixture::read(dir,"state.json");
        ApplicationController next(dir.path(),clockNow);
        next.initialize();
        QVERIFY(!next.trainStatus().ok());
        TransferSnapshot snapshot;
        QVERIFY(!next.transferSnapshot(snapshot).ok());
        QCOMPARE(bytes,fixture::read(dir,"state.json"));
    }

    void changedTimetable_data()
    {
        QTest::addColumn<QString>("kind");
        for (auto name:{"fare","departure","removed","short"}) QTest::newRow(name)<<QString(name);
    }
    void changedTimetable()
    {
        QFETCH(QString,kind);
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto r=trip(app,3);
        BookingPreview preview;
        QVERIFY(app.bookings().previewBooking(r,preview).ok());
        auto runs=app.trainManager().getAllTrains();
        if (kind=="fare") ++runs[1].segmentFares[0][SeatClass::Second];
        if (kind=="departure" || kind=="short") {
            auto &s=runs[1].stations[0];
            s.departureTime=s.arrivalTime=s.departureTime.addSecs(kind=="short"?-360:60);
        }
        if (kind=="removed") runs.removeAt(1);
        QTemporaryDir source;
        QVERIFY(JsonDataStore(source.path()).saveTrains(runs).ok());
        QVERIFY(fixture::write(dir,"trains.json",fixture::read(source,"trains.json")));
        ApplicationController updated(dir.path(),clockNow);
        updated.initialize();
        QVERIFY(updated.trainStatus().ok());
        const auto before=inventoryFixture::matrix(updated.trainManager());
        Order result;
        QVERIFY(!updated.bookings().createBooking(r,result,&preview).ok());
        QVERIFY(result.orderID.isEmpty());
        QCOMPARE(updated.orderCount(),0u);
        QCOMPARE(inventoryFixture::matrix(updated.trainManager()),before);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }
};
QTEST_GUILESS_MAIN(JourneyRecoveryTest)
#include "test_transferrecovery.moc"
