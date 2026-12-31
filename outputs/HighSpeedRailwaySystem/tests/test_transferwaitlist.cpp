// 候补以一笔完整需求入队，任一段不满足时所有已满足段仍可出售。
#include "JourneyFixtures.h"
using namespace journeyFixture;
using waitFixture::buy;
using waitFixture::release;
using waitFixture::join;
class TransferWaitTest : public QObject {
    Q_OBJECT
private slots:
    void courseNetwork()
    {
        auto app=ApplicationController::courseDemo();
        QCOMPARE(app.demoJourney(),QStringList({"海岬","云岭北","雪原"}));
        for (auto to : {"星川","云岭北","雪原"}) {
            auto q=query("海岬",to);
            q.passengerCount=2;
            q.mode=TransferMode::IncludeWaitlist;
            TransferSearchResults out;
            QVERIFY(app.searchTransfers(q,out).ok());
            QCOMPARE(out.routes.size(),q.endStation=="星川"?4:2);
            for (const auto &route:out.routes) {
                QVERIFY(!route.trainNumbers.contains("C203")); // 仅七分钟
                QCOMPARE(route.itinerary.legs.size(),q.endStation=="星川"?2:q.endStation=="云岭北"?3:4);
            }
            QVERIFY(out.routes.first().trainNumbers.contains("G815"));
            QCOMPARE(out.routes.first().status,RouteStatus::WAITLIST_REQUIRED);
            QCOMPARE(out.routes.last().status,RouteStatus::AVAILABLE);
        }
    }
    void partialRelease()
    {
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto a=buy(app,segment(0,"a"));
        auto b=buy(app,segment(1,"b"));
        auto r=trip(app,3);
        r.legs[2].preference.seatPosition=SeatPosition::Window;
        auto before=inventoryFixture::matrix(app.trainManager());
        const auto w=join(app,r);
        QCOMPARE(w.expectedLegCount,3);
        QCOMPARE(w.deadline,clockNow().addSecs(7200));
        QCOMPARE(app.waitlist().getWaitingList().size(),1);
        QCOMPARE(before,inventoryFixture::matrix(app.trainManager()));
        release(app,a);
        before=inventoryFixture::matrix(app.trainManager());
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(before,inventoryFixture::matrix(app.trainManager()));
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status,WaitStatus::WAITING);
        QCOMPARE(app.orderCount(),2u);
        release(app,b);
        QVERIFY(app.processWaitlist().ok());
        auto issued=app.waitlist().findWaitOrder(w.waitID).value();
        QCOMPARE(issued.status,WaitStatus::FULFILLED);
        auto order=app.bookings().findBooking(issued.fulfilledOrderID).value();
        QCOMPARE(order.legs.size(),3);
        QCOMPARE(order.totalAmount,1200);
        for (auto seat:app.bookings().describe(order.legs[2]).seats) QCOMPARE(seat.position,SeatPosition::Window);
        QCOMPARE(app.pendingCount(),0);
        const auto raw=fixture::read(dir,"state.json");
        QVERIFY(app.processWaitlist(true).ok());
        QCOMPARE(raw,fixture::read(dir,"state.json"));
    }
    void middleOnly()
    {
        QTemporaryDir dir;
        installChain(dir,4);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto old=buy(app,segment(1,"sold"));
        auto r=trip(app,4);
        QCOMPARE(r.selection->itinerary.availableSeatsByLeg,QVector<int>({6,0,6,6}));
        auto before=inventoryFixture::matrix(app.trainManager());
        auto w=join(app,r);
        QCOMPARE(before,inventoryFixture::matrix(app.trainManager()));
        release(app,old);
        ApplicationController restarted(dir.path(),clockNow);
        restarted.initialize();
        QCOMPARE(restarted.waitlist().findWaitOrder(w.waitID)->status,WaitStatus::FULFILLED);
        QCOMPARE(restarted.orderCount(),2u);
        QCOMPARE(restarted.logs(OperationType::Fulfilled).size(),1);
        QCOMPARE(restarted.logs(OperationType::EventProcessed).size(),1);
    }
    void terminal_data()
    {
        QTest::addColumn<QString>("kind");
        for (auto name:{"expire","cancel","price","rule","quote","manual","ready"}) QTest::newRow(name)<<QString(name);
    }
    void terminal()
    {
        QFETCH(QString,kind);
        QTemporaryDir dir;
        installChain(dir,3);
        auto now=clockNow();
        ApplicationController app(dir.path(),[&]{return now;});
        app.initialize();
        auto r=trip(app,3);
        if (kind=="ready") {
            QVERIFY(!app.waitlist().validateWaitRequest(r).ok());
            return;
        }
        auto sold=buy(app,segment(1,"sold"));
        if (kind=="manual" || kind=="quote") {
            if (kind=="quote") ++r.selection->itinerary.legs[1].fare;
            else r.legs[0].selectedSeatIDs={"solo","leaf"};
            QVERIFY(!app.waitlist().validateWaitRequest(r).ok());
            return;
        }
        auto w=join(app,r);
        if (kind=="expire") now=w.deadline;
        if (kind=="cancel") QVERIFY(app.waitlist().cancelWaitOrder(w.waitID,w.phoneNumber).ok());
        if (kind=="rule") {
            auto rules=app.settings();
            rules.minTransferMinutes=21;
            QVERIFY(app.saveSettings(rules).ok());
        }
        release(app,sold);
        if (kind=="price") {
            auto runs=app.trainManager().getAllTrains();
            ++runs.last().segmentFares[0][SeatClass::Second];
            QTemporaryDir source;
            QVERIFY(JsonDataStore(source.path()).saveTrains(runs).ok());
            QVERIFY(fixture::write(dir,"trains.json",fixture::read(source,"trains.json")));
        }
        ApplicationController next(dir.path(),[&]{return now;});
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        const auto expected = kind=="expire"?WaitStatus::EXPIRED:kind=="cancel"?WaitStatus::CANCELLED:WaitStatus::FAILED;
        QCOMPARE(next.waitlist().findWaitOrder(w.waitID)->status,expected);
        QCOMPARE(next.orderCount(),1u);
    }
};
QTEST_GUILESS_MAIN(TransferWaitTest)
#include "test_transferwaitlist.moc"
