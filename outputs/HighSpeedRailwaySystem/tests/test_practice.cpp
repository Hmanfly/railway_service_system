// 在临时目录核对练习排班、交易隔离及重启，不读取本机用户目录。
#include "infrastructure/ApplicationController.h"
#include <QtTest>

using namespace rail;
class PracticeTest : public QObject {
    Q_OBJECT
    static QDateTime clock() { return QDateTime::fromString("2032-02-28T22:15:00+08:00",Qt::ISODate); }
private slots:
    void schedule() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clock);
        app.initializePractice();
        QVERIFY2(app.trainStatus().ok(),qPrintable(app.trainStatus().message));
        QCOMPARE(app.trainCount(),112u);
        QCOMPARE(app.orderCount(),0u);
        QVERIFY(!QDir(dir.path()).exists("state.json"));
        QVector<TrainSearchResult> rows;
        auto query = app.suggestedQuery();
        QCOMPARE(query.serviceDate,clock().date());
        QVERIFY(app.search(query,TrainSortMode::DepartureTime,rows).ok());
        QCOMPARE(rows.size(),3);
        QCOMPARE(rows.last().arrivalTime.date(),QDate(2032,2,29));
        std::swap(query.startStation,query.endStation);
        query.serviceDate = query.serviceDate.addDays(1);
        QVERIFY(app.search(query,TrainSortMode::DepartureTime,rows).ok());
        QCOMPARE(rows.size(),3);
        QVERIFY(rows.first().arrivalTime > rows.first().departureTime);
        AdminRequest request;
        QVERIFY(!app.practicePlans(clock().date(),request).ok());
        QVERIFY(app.practicePlans(clock().date().addDays(1),request).ok());
        QCOMPARE(request.definitions.size(),16);
    }
    void sellableIntervals() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clock);
        app.initializePractice();
        const auto id = app.admin().list().first().runID;
        TransferRoute route;
        QVERIFY(app.directOffer(id,0,4,SeatClass::Second,2,route).ok());
        QCOMPARE(route.status,RouteStatus::AVAILABLE);
        QCOMPARE(route.groupFare,2*route.itinerary.totalFare);
        QVERIFY(app.directOffer(id,0,4,SeatClass::Business,4,route).ok());
        QCOMPARE(route.status,RouteStatus::WAITLIST_REQUIRED);
        QVERIFY(!app.directOffer(id,-1,1,SeatClass::Business,1,route).ok());
        QVERIFY(!app.directOffer(id,2,2,SeatClass::Business,1,route).ok());
        QVERIFY(!app.directOffer(id,0,4,SeatClass::First,0,route).ok());
    }
    void keepEdits() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clock);
        app.initializePractice();
        const auto id = app.admin().list().first().runID;
        AdminRequest remove{AdminAction::Remove,id,{}};
        AdminPreview preview;
        QVERIFY(app.admin().preview(remove,preview).ok());
        QVERIFY(app.admin().commit(remove,preview).ok());
        ApplicationController next(dir.path(),clock);
        next.initializePractice();
        QCOMPARE(next.trainCount(),111u);
        QVERIFY(!next.trainManager().findTrain(id));
    }
    void isolation() {
        QTemporaryDir dir;
        ApplicationController normal(dir.path(),clock);
        normal.initialize();
        AdminRequest request;
        QVERIFY(!normal.practicePlans(clock().date(),request).ok());
        QVERIFY(!QDir(dir.path()).exists("trains.json"));
        QFile file(dir.filePath("state.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("invalid");
        file.close();
        ApplicationController app(dir.path(),clock);
        app.initializePractice();
        QVERIFY(!app.trainStatus().ok());
        QVERIFY(!QDir(dir.path()).exists("trains.json"));
    }
};
QTEST_GUILESS_MAIN(PracticeTest)
#include "test_practice.moc"
