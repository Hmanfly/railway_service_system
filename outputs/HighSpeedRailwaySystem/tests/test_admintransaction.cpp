// 静态提交的故障、过期预览与真实引用竞争，正式数据只在独立临时目录中建立。
#include "StatisticsFixtures.h"
#include "services/BookingTransactionService.h"
#include <QLockFile>
using namespace sf;
class AdminTransactionTest:public QObject {
    Q_OBJECT
    AdminRequest create() {return {AdminAction::Create,{}, {train("777",{"A","D"},210)}};}
private slots:
    void firstAndModify() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto admin=app.admin();
        AdminPreview p;
        auto r=create();
        QVERIFY(admin.preview(r,p).ok());
        QVERIFY(admin.commit(r,p).ok());
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        r.action=AdminAction::Edit; r.source="777";
        r.definitions[0].stations[1].stationName="E";
        QVERIFY(admin.preview(r,p).ok());
        QVERIFY(admin.commit(r,p).ok());
        QCOMPARE(admin.list().first().stations.last().stationName,"E");
        r={AdminAction::Remove,"777",{}};
        QVERIFY(admin.preview(r,p).ok());
        QVERIFY(admin.commit(r,p).ok());
        QJsonArray history;
        QVERIFY(admin.history(history).ok());
        QCOMPARE(history.size(),3);
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(app.trainCount(),0u);
    }
    void preserve() {
        Session a;
        buy(a.app,path(2,"sold",6));
        join(a.app,path(2,"queued"));
        auto bytes=fixture::read(a.dir,"state.json");
        auto admin=a.app.admin();
        AdminPreview p;
        QVERIFY(!admin.preview({AdminAction::Remove,"21",{}},p).ok());
        auto t=*a.app.trainManager().findTrain("20");
        t.seats.removeLast();
        QVERIFY(!admin.preview({AdminAction::Edit,"20",{t}},p).ok());
        Train copy;
        QVERIFY(TrainAdminService::copyPlan(t,t.serviceDate.addDays(1),copy).ok());
        AdminRequest r{AdminAction::Copy,"20",{copy}};
        QVERIFY(admin.preview(r,p).ok());
        QVERIFY(admin.commit(r,p).ok());
        QCOMPARE(fixture::read(a.dir,"state.json"),bytes);
        QVERIFY(a.app.reloadTrains().ok());
        QVERIFY(SeatAllocator::hasReservations(*a.app.trainManager().findTrain("20")));
        QVERIFY(!SeatAllocator::hasReservations(*a.app.trainManager().findTrain(copy.runID)));
    }
    void stale() {
        Session a;
        ApplicationController other(a.dir.path(),[&]{return a.now;});
        other.initialize();
        AdminPreview p;
        auto admin=a.app.admin();
        auto r=create();
        QVERIFY(admin.preview(r,p).ok());
        r.definitions.first().trainNumber="G888";
        QVERIFY(!admin.commit(r,p).ok());
        buy(other,path(1,"before"));
        QCOMPARE(admin.commit(create(),p).code,Code::StaleState);
        QVERIFY(a.app.reloadTrains().ok());
        QVERIFY(admin.preview(r,p).ok());
        QVERIFY(admin.commit(r,p).ok());
        Order order;
        QVERIFY(!other.bookings().createBooking(path(1,"after"),order).ok());
    }
    void faults_data() {
        QTest::addColumn<QString>("fault");
        for (QString s:{"short-write","disk-error","commit","lock","digest","backup"})
            QTest::addRow("%s",qPrintable(s))<<s;
    }
    void faults() {
        QFETCH(QString,fault);
        Session a;
        BookingState live;
        StateDataStore store(a.dir.path());
        QVERIFY(BookingTransactionService(live,store).restore().ok());
        TrainAdminService service(live,store,clockNow,{},[&](auto path){return std::make_unique<bookingFixture::FaultFile>(path,fault);});
        AdminPreview p;
        QVERIFY(service.preview(create(),p).ok());
        QLockFile lock(store.lockPath());
        if (fault=="lock") QVERIFY(lock.tryLock());
        if (fault=="digest") fixture::write(a.dir,"trains.json",fixture::read(a.dir,"trains.json")+" ");
        if (fault=="backup") QVERIFY(QDir(a.dir.path()).mkpath("backup/trains.json"));
        auto before=fixture::read(a.dir,"trains.json");
        auto failed=service.commit(create(),p);
        QCOMPARE(failed.code,fault=="lock"?Code::Locked:fault=="digest"?Code::StaleState:Code::WriteError);
        QCOMPARE(fixture::read(a.dir,"trains.json"),before);
        QVERIFY(!live.trains.findTrain("777"));
    }
};
QTEST_GUILESS_MAIN(AdminTransactionTest)
#include "test_admintransaction.moc"
