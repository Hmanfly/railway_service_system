// 车次发布、交易竞争及静态文件提交后异常退出，均在一次性目录。
#include "StatisticsFixtures.h"
#include "services/BookingTransactionService.h"
#include <QProcess>
using namespace sf;
class AdminIntegration:public QObject {
    Q_OBJECT
    static AdminRequest add() { return {AdminAction::Create,{}, {train("720",{"New","A"},105)}}; }
private slots:
    void lifecycle() {
        Session s;
        auto admin=s.app.admin();
        AdminPreview preview;
        auto r=add();
        auto q=transferFixture::query("New","D");
        TransferSearchResults results;
        QVERIFY(!s.app.searchTransfers(q,results).ok() || results.routes.isEmpty());
        QVERIFY(admin.preview(r,preview).ok());
        QVERIFY(admin.commit(r,preview).ok());
        QVERIFY(s.app.searchTransfers(q,results).ok());
        QVERIFY(!results.routes.isEmpty());
        QVERIFY(results.routes.first().itinerary.legs.size()>=2);
        QVector<TrainSearchResult> direct;
        QVERIFY(s.app.search({"New","A",q.serviceDate},TrainSortMode::DepartureTime,direct).ok());
        QCOMPARE(direct.size(),1);QCOMPARE(direct.first().availableSeatCount,6);
        auto order=buy(s.app,path(720,"buy",6));
        auto w=join(s.app,path(720,"wait",2));
        release(s.app,order);
        QVERIFY(admin.preview({AdminAction::Create,{}, {train("721",{"C","Q"},140)}},preview).ok());
        QVERIFY(s.app.processWaitlist().ok());
        QCOMPARE(s.app.waitlist().findWaitOrder(w.waitID)->status,WaitStatus::FULFILLED);
        auto changed=admin.commit({AdminAction::Create,{}, {train("721",{"C","Q"},140)}},preview);
        QVERIFY(!changed.ok());
        auto bad=r.definitions.first();
        bad.stations[1].stationName="Other";
        QCOMPARE(admin.preview({AdminAction::Edit,"720",{bad}},preview).code,Code::InUse);
        QVERIFY(!admin.preview({AdminAction::Remove,"720",{}},preview).ok());
        QVERIFY(s.app.reloadTrains().ok());
        QCOMPARE(s.app.orderCount(),2u);
        QJsonArray history;
        QVERIFY(admin.history(history).ok());
        QCOMPARE(history.size(),1);
        QVERIFY(s.app.search({"New","A",q.serviceDate},TrainSortMode::DepartureTime,direct).ok());
        QCOMPARE(direct.first().availableSeatCount,4);
    }
    void crash() {
        const auto pathName=qEnvironmentVariable("RAIL_ADMIN_CRASH_TEST");
        if (!pathName.isEmpty()) {
            StateDataStore storage(pathName);
            BookingState state;
            QVERIFY(BookingTransactionService(state,storage).restore().ok());
            TrainAdminService admin(state,storage,clockNow,{},[](auto name){return std::make_unique<bookingFixture::StopAfterCommit>(name);});
            AdminPreview p;
            QVERIFY(admin.preview(add(),p).ok());
            QVERIFY(admin.commit(add(),p).ok());
            QFAIL("未触发退出钩子");
        }
        Session s;
        buy(s.app,path(2,"paid",6));
        join(s.app,path(2,"queued"));
        auto state=fixture::read(s.dir,"state.json");
        QProcess child;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("RAIL_ADMIN_CRASH_TEST",s.dir.path());
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(),{"crash"});
        QVERIFY(child.waitForFinished());
        QCOMPARE(child.exitCode(),86);
        QCOMPARE(fixture::read(s.dir,"state.json"),state);
        QVERIFY(s.app.reloadTrains().ok());
        QVERIFY(s.app.trainManager().findTrain("720"));
        QVERIFY(SeatAllocator::hasReservations(*s.app.trainManager().findTrain("21")));
        QCOMPARE(s.app.waitlist().getWaitingList().size(),1);
        QJsonArray history;
        QVERIFY(s.app.admin().history(history).ok());
        QCOMPARE(history.size(),1);
        QVERIFY(s.app.syncJournal().ok());
    }
};
QTEST_GUILESS_MAIN(AdminIntegration)
#include "test_adminintegration.moc"
