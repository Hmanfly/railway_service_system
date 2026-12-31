// 整单预览覆盖人数、日期、席别、端点及首中末段失败。
#include "ChangeFixtures.h"
using namespace changeFixture;
class ChangeTest : public QObject {
    Q_OBJECT
private slots:
    void replaceEndpoints()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto old=buy(app,path(1,"origin",2));
        auto request=change(old,63);
        ChangePreview p;
        QVERIFY(!app.changes().previewChange(request,p).ok());
        request.allowEndpointChange=true;
        QVERIFY(app.changes().previewChange(request,p).ok());
        ChangeRecord receipt;
        QVERIFY(app.changes().changeOrder(request,p,receipt).ok());
        ApplicationController cold(dir.path(),clockNow);
        cold.initialize();
        auto current=cold.bookings().findBooking(old.orderID);
        QVERIFY(current);
        QCOMPARE(current->changeHistory.first().newSchedule.first().fromStation,"B");
        QCOMPARE(current->changeHistory.first().newSchedule.last().toStation,"C");
        QCOMPARE(current->passengerNames,old.passengerNames);
        release(cold,*current);
        QVERIFY(!SeatAllocator::hasReservations(*cold.trainManager().findTrain("63")));
    }
    void preview_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");
        QTest::addColumn<int>("count");
        for (int n:{1,3}) {
            for (auto pair:QList<QPair<int,int>>{{1,50},{1,53},{2,2},{2,3},{3,1},{4,2},{1,4}})
                QTest::addRow("%d-to-%d-%d",pair.first,pair.second,n)<<pair.first<<pair.second<<n;
        }
    }
    void preview()
    {
        QFETCH(int,from); QFETCH(int,to); QFETCH(int,count);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(from,"original",count));
        const auto before=matrix(app.trainManager());
        ChangePreview p;
        auto s=app.changes().previewChange(change(o,to),p);
        QVERIFY2(s.ok(),qPrintable(s.message));
        QCOMPARE(p.proposal.newLegs.size(),to>4?1:to);
        QCOMPARE(p.proposal.priceDifference,(to==50?13000:to==3?9999:10000)*count-o.totalAmount);
        for (auto &leg:p.proposal.newLegs) QCOMPARE(leg.seatIDs.size(),count);
        QCOMPARE(p.proposal.settlementStatus,SettlementStatus::Pending);
        QCOMPARE(matrix(app.trainManager()),before);
        QCOMPARE(app.revision(),1);
        ChangeRecord receipt;
        auto done=app.changes().changeOrder(change(o,to),p,receipt);
        QVERIFY2(done.ok(),qPrintable(done.message));
        QVERIFY(app.reloadTrains().ok());
        auto updated=app.bookings().findBooking(o.orderID);
        QVERIFY(updated);
        QCOMPARE(updated->passengerNames,o.passengerNames);
        QCOMPARE(updated->expectedLegCount,p.proposal.newLegs.size());
        QCOMPARE(updated->totalAmount,p.proposal.newAmount);
        QCOMPARE(app.orderCount(),1u);
        if (from>1) {
            Order repeated;
            QVERIFY(app.bookings().createBooking(path(from,"original",count),repeated).ok());
            QCOMPARE(repeated.orderID,o.orderID);
        }
    }
    void blocked_data()
    {
        QTest::addColumn<int>("index");
        for (int i=0;i<3;++i) QTest::addRow("leg%d",i)<<i;
    }
    void blocked()
    {
        QFETCH(int,index);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(1,"original"));
        auto block=path(3,"block",6);
        block.legs={block.legs.at(index)};
        buy(app,block);
        const auto before=matrix(app.trainManager());
        ChangePreview p;
        QVERIFY(!app.changes().previewChange(change(o,3),p).ok());
        QCOMPARE(matrix(app.trainManager()),before);
        QCOMPARE(app.revision(),2);
    }
    void restrictions()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(1,"original",1));
        ChangePreview p;
        auto r=change(o,2);
        auto preview=[&]{return app.changes().previewChange(r,p).ok();};
        r.replacement.legs.removeLast();
        QVERIFY(!preview());
        r=change(o,1);
        r.replacement.legs.first().preference.seatClass=SeatClass::First;
        QVERIFY(preview());
        QCOMPARE(p.proposal.newLegs.first().seatClass,SeatClass::First);
        r.replacement.passengerNames.first()="其他人";
        QVERIFY(!preview());
        r.orderID="missing";
        QVERIFY(!preview());
    }
};
QTEST_GUILESS_MAIN(ChangeTest)
#include "test_change.moc"
