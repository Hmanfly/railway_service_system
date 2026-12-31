// 子进程在真实文件提交点两侧强制退出，父进程重新从磁盘恢复。
#include "ChangeFixtures.h"
#include <QProcess>
using namespace changeFixture;
namespace {
class StopBeforeCommit final : public QSaveFile {
public:
    using QSaveFile::QSaveFile;
    qint64 writeData(const char *,qint64) override { std::_Exit(85); }
};

int child(const QString &dir,const QString &mode)
{
    ApplicationController app(dir,clockNow,[mode](const QString &file)->std::unique_ptr<QSaveFile> {
        if (mode=="before") return std::make_unique<StopBeforeCommit>(file);
        if (mode=="after") return std::make_unique<bookingFixture::StopAfterCommit>(file);
        return std::make_unique<QSaveFile>(file);
    });
    if (!app.reloadTrains().ok()) return 1;
    auto o=app.bookings().getBookingHistory().first();
    auto r=change(o,3,"child");
    ChangePreview p;
    ChangeRecord c;
    if (!app.changes().previewChange(r,p).ok()) return 2;
    return app.changes().changeOrder(r,p,c).ok()?0:3;
}
}
class ChangeRecoveryTest : public QObject {
    Q_OBJECT
private slots:
    void failure_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto m:{"disk-error","short-write","commit","backup","fare","remove","schedule","occupied"})
            QTest::newRow(m)<<QString(m);
    }
    void failure()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController first(dir.path(),clockNow);
        first.initialize();
        auto o=buy(first,path(1,"old"));
        ApplicationController app(dir.path(),clockNow,[mode](const QString &file)->std::unique_ptr<QSaveFile> {
            if (mode=="disk-error" || mode=="short-write" || mode=="commit")
                return std::make_unique<bookingFixture::FaultFile>(file,mode);
            return std::make_unique<QSaveFile>(file);
        });
        QVERIFY(app.reloadTrains().ok());
        auto r=change(o,2);
        r.replacement.legs[1].selectedSeatIDs={"pair-left","pair-right"};
        ChangePreview p;
        ChangeRecord c;
        auto check=app.changes().previewChange(r,p);
        QVERIFY2(check.ok(),qPrintable(check.message));
        if (mode=="backup") QVERIFY(fixture::write(dir,"backup","blocked"));
        if (mode=="occupied") buy(first,path(2,"another",6));
        if (mode=="fare" || mode=="remove" || mode=="schedule") {
            auto runs=app.trainManager().getAllTrains();
            if (mode=="fare") ++runs[1].segmentFares[0][SeatClass::Second];
            if (mode=="schedule") runs[1].stations[1].arrivalTime=at(209);
            if (mode=="remove") runs.removeAt(1);
            QVERIFY(JsonDataStore(dir.path()).saveTrains(runs).ok());
        }
        auto bytes=fixture::read(dir,"state.json");
        auto before=matrix(app.trainManager());
        QVERIFY(!app.changes().changeOrder(r,p,c).ok());
        QVERIFY(c.changeID.isEmpty());
        QCOMPARE(fixture::read(dir,"state.json"),bytes);
        QCOMPARE(matrix(app.trainManager()),before);
        QCOMPARE(app.pendingCount(),0);
        QCOMPARE(app.logs().size(),1);
        QCOMPARE(app.revision(),1);
    }
    void crash_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto m:{"before","after","other-process"}) QTest::newRow(m)<<QString(m);
    }
    void crash()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(2,"old"));
        auto r=change(o,1);
        ChangeRecord c;
        ChangePreview p;
        QVERIFY(app.changes().previewChange(r,p).ok());
        QProcess process;
        process.start(QCoreApplication::applicationFilePath(),{"--child",dir.path(),mode});
        QVERIFY(process.waitForFinished(20000));
        QCOMPARE(process.exitCode(),mode=="before"?85:mode=="after"?86:0);
        if (mode!="before") QCOMPARE(app.changes().changeOrder(r,p,c).code,Code::StaleState);
        ApplicationController recovered(dir.path(),clockNow);
        QVERIFY(recovered.reloadTrains().ok());
        QCOMPARE(recovered.revision(),mode=="before"?1:2);
        auto current=recovered.bookings().findBooking(o.orderID);
        QVERIFY(current);
        QCOMPARE(current->legs.size(),mode=="before"?2:3);
        QCOMPARE(current->changeHistory.size(),mode=="before"?0:1);
        QCOMPARE(recovered.pendingCount(),mode=="before"?0:1);
        QCOMPARE(recovered.orderCount(),1u);
        for (auto &leg:current->legs) {
            auto run=recovered.trainManager().findTrain(leg.runID);
            for (const auto &seat:run->seats)
                QCOMPARE(seat.occupiedByOrderID.first()==o.orderID,leg.seatIDs.contains(seat.seatID));
        }
    }
    void series_data()
    {
        QTest::addColumn<int>("n");
        QTest::newRow("refund110")<<2;
        QTest::newRow("refund150")<<3;
    }
    void series()
    {
        QFETCH(int,n);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto empty=matrix(app.trainManager());
        auto o=buy(app,path(1,"original",1));
        ChangePreview first;
        ChangeRecord c;
        for (int i=0;i<n;++i) {
            auto r=change(o,50+i,QString::number(i));
            ChangePreview p;
            QVERIFY(app.changes().previewChange(r,p).ok());
            if (!i) first=p;
            QVERIFY(app.changes().changeOrder(r,p,c).ok());
            const QList<Money> differences={3000,-2000,4000};
            QCOMPARE(c.priceDifference,differences.at(i));
            QVERIFY(app.reloadTrains().ok());
        }
        QVERIFY(app.changes().changeOrder(change(o,50,"0"),first,c).ok());
        QCOMPARE(c.newAmount,13000);
        auto current=app.bookings().findBooking(o.orderID);
        QCOMPARE(current->totalAmount,n==2?11000:15000);
        QCOMPARE(current->changeHistory.size(),n);
        QCOMPARE(current->changeHistory.first().changeID,c.changeID);
        QVERIFY(app.processWaitlist().ok());
        auto result=release(app,*current);
        QCOMPARE(result.record.refundAmount,current->totalAmount);
        ApplicationController restarted(dir.path(),clockNow);
        restarted.initialize();
        QVERIFY(restarted.trainStatus().ok());
        QCOMPARE(matrix(restarted.trainManager()),empty);
        QVERIFY(!restarted.changes().previewChange(change(o,53),first).ok());
        QCOMPARE(restarted.changes().getChangeHistory(o.orderID).size(),n);
        QVERIFY(restarted.changes().findChangeRecord(o.orderID,c.changeID));
    }
};
int main(int argc,char **argv)
{
    QCoreApplication app(argc,argv);
    if (argc==4 && app.arguments()[1]=="--child") return child(app.arguments()[2],app.arguments()[3]);
    ChangeRecoveryTest test;
    return QTest::qExec(&test,argc,argv);
}
#include "test_changerecovery.moc"
