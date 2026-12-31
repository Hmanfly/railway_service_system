// 数据交换不复制动态占用、旅客信息和维护日志。
#include "StatisticsFixtures.h"
using namespace sf;
class TrainImportTest:public QObject {
    Q_OBJECT
private slots:
    void roundTrip() {
        Session a;
        auto sold=buy(a.app,path(2,"book"));
        auto service=a.app.admin();
        QTemporaryDir target;
        auto file=target.filePath("plans.json");
        QVERIFY(!service.exportRuns(a.dir.filePath("trains.json"),{"20"}).ok());
        QVERIFY(service.exportRuns(file,{"20","21"}).ok());
        auto bytes=fixture::read(target,"plans.json");
        QVERIFY(!bytes.contains(sold.phoneNumber.toUtf8()) && !bytes.contains("occupiedByOrderID") && !bytes.contains("maintenance"));
        ApplicationController next(target.path(),clockNow);
        next.initialize();
        AdminRequest r;
        QVERIFY(next.admin().readImport(file,r).ok());
        AdminPreview p;
        QVERIFY(next.admin().preview(r,p).ok());
        QVERIFY(next.admin().commit(r,p).ok());
        QCOMPARE(next.trainCount(),2u);
        QVERIFY(!SeatAllocator::hasReservations(*next.trainManager().findTrain("20")));
        QCOMPARE(service.preview(r,p).code,Code::DuplicateID);
        r.skipConflicts=true;
        r.definitions.append(train("999",{"A","Y"},90));
        QVERIFY(service.preview(r,p).ok());
        QCOMPARE(p.skipped.size(),2);
        QVERIFY(service.commit(r,p).ok());
        QVERIFY(SeatAllocator::hasReservations(*a.app.trainManager().findTrain("20")));
    }
    void malformed() {
        Session a;
        auto admin=a.app.admin();
        AdminRequest req;
        auto t=train("777",{"A","B"},120);
        for (auto bytes:{QByteArray("{"),QByteArray("{\"schemaVersion\":2,\"trains\":[]}"),
                         QJsonDocument(JsonDataStore::encodePlans({t,t})).toJson()}) {
            fixture::write(a.dir,"incoming.json",bytes);
            QVERIFY(!admin.readImport(a.dir.filePath("incoming.json"),req).ok());
        }
    }
};
QTEST_GUILESS_MAIN(TrainImportTest)
#include "test_trainimport.moc"
