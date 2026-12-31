// 子进程故意在启动调度前、退票持久化后购票。以进程管道同步，完全不依赖 QTimer 的先后。
#include "JourneyFixtures.h"
#include "TransactionFiles.h"
#include <QProcess>
#include <QLockFile>
#include <iostream>
using namespace journeyFixture;
namespace {
int child(const QString &path, const QString &mode)
{
    if (mode=="crash") {
        ApplicationController writer(path,clockNow,[](const QString &file) {
            return std::make_unique<bookingFixture::StopAfterCommit>(file);
        });
        writer.initialize();
        Order result;
        (void)writer.bookings().createBooking(trip(writer,4),result);
        return 3;
    }
    ApplicationController contender(path,clockNow);
    // 只重载不启动定时器，保证直购确实先于调度进入 transact。
    if (!contender.reloadTrains().ok()) return 1;
    Order result;
    if (mode=="stale") {
        std::cout<<"ready"<<std::endl;
        std::cin.get();
        return contender.bookings().createBooking(segment(1,"early"),result).code==Code::StaleState ? 0 : 4;
    }
    auto check=contender.bookings().createBooking(segment(1,"competing"),result);
    return check.code==Code::InUse && result.orderID.isEmpty() && contender.pendingCount()==1 ? 0 : 5;
}
}
class JourneyTransactionTest : public QObject {
    Q_OBJECT
private slots:
    void competition()
    {
        QTemporaryDir dir;
        installChain(dir,3);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto old=waitFixture::buy(app,segment(1,"sold"));
        auto w=waitFixture::join(app,trip(app,3,6));
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),{"--child",dir.path(),"stale"});
        QVERIFY(child.waitForReadyRead(10000));
        QCOMPARE(child.readLine().trimmed(),"ready");
        waitFixture::release(app,old);
        const auto bytes=fixture::read(dir,"state.json");
        child.write("x");
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitCode(),0);
        child.start(QCoreApplication::applicationFilePath(),{"--child",dir.path(),"new"});
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitCode(),0);
        QCOMPARE(bytes,fixture::read(dir,"state.json"));
        Order result;
        QCOMPARE(app.bookings().createBooking(segment(1,"competing"),result).code,Code::InUse);
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status,WaitStatus::FULFILLED);
        QCOMPARE(app.bookings().createBooking(segment(1,"competing"),result).code,Code::InsufficientSeats);
        QCOMPARE(app.orderCount(),2u);
    }
    void afterCommit()
    {
        QTemporaryDir dir;
        installChain(dir,4);
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(),{"--child",dir.path(),"crash"});
        QVERIFY(child.waitForFinished(12000));
        QCOMPARE(child.exitCode(),86);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        QCOMPARE(app.orderCount(),1u);
        const auto order=app.bookings().getBookingHistory().first();
        QCOMPARE(order.legs.size(),4);
        Order again;
        QVERIFY(app.bookings().createBooking(trip(app,4),again).ok());
        QCOMPARE(again.orderID,order.orderID);
        QCOMPARE(app.revision(),1);
        QCOMPARE(app.logs().size(),1);
    }
    void rollback_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto mode:{"short-write","disk-error","commit","locked"}) QTest::newRow(mode)<<QString(mode);
    }
    void rollback()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        installChain(dir,4);
        ApplicationController app(dir.path(),clockNow,[&](const QString &path) {
            return std::make_unique<bookingFixture::FaultFile>(path,mode);
        });
        app.initialize();
        auto r=trip(app,4);
        QLockFile lock(StateDataStore(dir.path()).lockPath());
        if (mode=="locked") QVERIFY(lock.tryLock());
        auto before=inventoryFixture::matrix(app.trainManager());
        Order o;
        QVERIFY(!app.bookings().createBooking(r,o).ok());
        QVERIFY(o.orderID.isEmpty());
        QCOMPARE(app.revision(),0);
        QCOMPARE(app.orderCount(),0u);
        QVERIFY(app.logs().isEmpty());
        QCOMPARE(inventoryFixture::matrix(app.trainManager()),before);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }
};
int main(int argc,char **argv)
{
    QCoreApplication app(argc,argv);
    if (argc==4 && app.arguments()[1]=="--child") return child(app.arguments()[2],app.arguments()[3]);
    JourneyTransactionTest test;
    return QTest::qExec(&test,argc,argv);
}
#include "test_transfertransaction.moc"
