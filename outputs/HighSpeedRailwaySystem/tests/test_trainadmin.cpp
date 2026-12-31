// 候选计划的结构、时序及拓扑检查。
#include "StatisticsFixtures.h"
#include "services/TrainAdminService.h"
using namespace sf;
class TrainAdminTest:public QObject {
    Q_OBJECT
private slots:
    void copyOvernight() {
        auto app=ApplicationController::courseDemo(false);
        auto old=*app.trainManager().findTrain("DEMO-N1");
        Train next;
        QVERIFY(TrainAdminService::copyPlan(old,old.serviceDate.addDays(4),next).ok());
        QVERIFY(next.runID!=old.runID);
        QCOMPARE(next.stations.last().arrivalTime,old.stations.last().arrivalTime.addDays(4));
        QVERIFY(SeatAllocator::hasReservations(old));
        QVERIFY(!SeatAllocator::hasReservations(next));
    }
    void layout() {
        Train t;
        for (int i=0;i<3;++i) QVERIFY(TrainAdminService::addCarriage(t,i+1,3,SeatClass(i)).ok());
        QCOMPARE(t.seats.size(),36);
        QCOMPARE(t.seats[1].seatPosition,SeatPosition::Middle);
        QVERIFY(!TrainAdminService::addCarriage(t,1,1,SeatClass::First).ok());
    }
    void invalid_data() {
        QTest::addColumn<QString>("field");
        for (QString s:{"duplicate","station","time","order","fare","seat","none","segments","negative"}) QTest::addRow("%s",qPrintable(s))<<s;
    }
    void invalid() {
        QFETCH(QString,field);
        BookingState state;
        auto t=train("1",{"A","B","C"},180);
        if (field=="duplicate") QVERIFY(state.trains.addTrain(t).ok());
        if (field=="station") t.stations[1].stationName="A";
        if (field=="time") t.stations[1].arrivalTime={};
        if (field=="order") t.stations.swapItemsAt(0,1);
        if (field=="fare") t.segmentFares[0].clear();
        if (field=="seat") t.seats.append(t.seats.first());
        if (field=="none") t.seats.clear();
        if (field=="segments") t.segmentFares.removeLast();
        if (field=="negative") t.segmentFares[0][SeatClass::Second]=-1;
        AdminPreview p;
        QVERIFY(!TrainAdminService::candidate(state,{AdminAction::Create,{}, {t}},p).ok());
    }
};
QTEST_GUILESS_MAIN(TrainAdminTest)
#include "test_trainadmin.moc"
