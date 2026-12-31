// 真实候补调度与净释放，重复处理、重启与同号异车均不得重复出票。
#include "ChangeFixtures.h"
using namespace changeFixture;
class ChangeEventsTest : public QObject {
    Q_OBJECT
private slots:
    void difference_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto name:{"same","overlap","other-run","one-seat"}) QTest::newRow(name)<<QString(name);
    }
    void difference()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto input=path(60,"old");
        input.legs[0].toIndex=3;
        auto o=buy(app,input);
        auto r=change(o,60);
        auto &legs=r.replacement.legs;
        if (mode=="overlap") legs.append(path(61,"").legs.first());
        else if (mode=="other-run") legs=path(1,"").legs;
        else legs[0].toIndex=3;
        if (mode=="one-seat") legs[0].selectedSeatIDs={o.legs.first().seatIDs.first(),"leaf"};
        InventoryChangeEvent event;
        int notifications=0;
        app.setInventoryChangeListener([&](const auto &e){++notifications;event=e;});
        ChangePreview p;
        ChangeRecord c;
        auto status=app.changes().previewChange(r,p);
        QVERIFY2(status.ok(),qPrintable(status.message));
        QVERIFY(app.changes().changeOrder(r,p,c).ok());
        QVERIFY(app.changes().changeOrder(r,p,c).ok());
        QCOMPARE(notifications,int(mode!="same"));
        QCOMPARE(app.pendingCount(),notifications);
        if (notifications) {
            QCOMPARE(event.intervals.size(),1);
            QCOMPARE(event.eventID,c.changeID);
            const auto &part=event.intervals.first();
            QCOMPARE(part.runID,"60");
            QCOMPARE(part.fromIndex,mode=="overlap"?1:0);
            QCOMPARE(part.toIndex,3);
            QCOMPARE(part.seatIDs.size(),mode=="one-seat"?1:2);
            if (mode=="overlap") QCOMPARE(c.newLegs.first().seatIDs,o.legs.first().seatIDs);
        }
        ApplicationController copy(dir.path(),clockNow);
        QVERIFY(copy.reloadTrains().ok());
        QCOMPARE(copy.pendingCount(),notifications);
        QVERIFY(copy.processWaitlist().ok());
        QCOMPARE(copy.pendingCount(),0);
    }
    void priority()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(2,"old",6));
        auto w=join(app,path(2,"wait",6));
        auto r=change(o,1);
        ChangePreview p;
        ChangeRecord c;
        QVERIFY(app.changes().previewChange(r,p).ok());
        QVERIFY(app.changes().changeOrder(r,p,c).ok());
        auto back=change(o,2,"back");
        QVERIFY(app.changes().previewChange(back,p).ok());
        QCOMPARE(app.changes().changeOrder(back,p,c).code,Code::InUse);
        Order other;
        QCOMPARE(app.bookings().createBooking(path(2,"direct"),other).code,Code::InUse);
        ApplicationController recovery(dir.path(),clockNow);
        recovery.initialize();
        QVERIFY(recovery.processWaitlist().ok());
        QCOMPARE(recovery.orderCount(),2u);
        QCOMPARE(recovery.pendingCount(),0);
        auto wait=recovery.waitlist().findWaitOrder(w.waitID);
        QVERIFY(wait && wait->status==WaitStatus::FULFILLED);
        auto issued=recovery.bookings().getBookingHistory(wait->fulfilledOrderID).first();
        auto reroute=change(issued,3,"again");
        QVERIFY(recovery.changes().previewChange(reroute,p).ok());
        auto result=recovery.changes().changeOrder(reroute,p,c);
        QVERIFY2(result.ok(),qPrintable(result.message));
        QVERIFY(recovery.reloadTrains().ok());
        QCOMPARE(recovery.orderCount(),2u);
    }
};
QTEST_GUILESS_MAIN(ChangeEventsTest)
#include "test_changeevents.moc"
