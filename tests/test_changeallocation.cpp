// 候选库存中可用的座位必须仍由正式原单持有。
#include "ChangeFixtures.h"
using namespace changeFixture;
class ChangeAllocationTest : public QObject {
    Q_OBJECT
private slots:
    void seatView()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto old=buy(app,path(1,"original"));
        auto leg=path(1,"new").legs.first();
        SeatInventoryView view;
        SeatAllocationPlan plan;
        auto check=[&]{return app.changes().seatView(old.orderID,leg,view,plan);};
        QVERIFY(check().ok());
        QCOMPARE(view.availableSeatCount,6);
        QCOMPARE(plan.selectedSeatIDs,old.legs.first().seatIDs);
        leg.selectedSeatIDs={"solo","leaf"};
        QVERIFY(check().ok());
        QCOMPARE(plan.selectedSeatIDs,leg.selectedSeatIDs);
        leg.preference.seatPosition=SeatPosition::Window;
        QVERIFY(!check().ok());
        leg.selectedSeatIDs.clear();
        leg.preference.preferredCarriage=99;
        QVERIFY(!check().ok());
        leg.preference.allowFallback=true;
        QVERIFY(check().ok());
        leg.preference.seatClass=SeatClass::Business;
        QVERIFY(!check().ok());
        QCOMPARE(app.revision(),1);
    }
    void privateRelease()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(4,"original",6));
        auto before=matrix(app.trainManager());
        TransferSnapshot s;
        QVERIFY(app.changes().snapshot(o.orderID,s).ok());
        for (const auto &t:s.runs) QVERIFY(!SeatAllocator::hasReservations(t));
        QCOMPARE(before,matrix(app.trainManager()));
        QCOMPARE(app.revision(),1);
    }
};
QTEST_GUILESS_MAIN(ChangeAllocationTest)
#include "test_changeallocation.moc"
