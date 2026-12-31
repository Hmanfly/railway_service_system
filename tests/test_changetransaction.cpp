// 所有故障均在独立目录注入，逐字节比较正式文件和完整区间占用。
#include "ChangeFixtures.h"
#include <QLockFile>
using namespace changeFixture;
class ChangeTransactionTest : public QObject {
    Q_OBJECT
private slots:
    void rollback_data()
    {
        QTest::addColumn<QString>("mode");
        for (auto m:{"locked","payment","refund","seat","digest","duplicate","expired","departed","revision"})
            QTest::newRow(m)<<QString(m);
    }
    void rollback()
    {
        QFETCH(QString,mode);
        QTemporaryDir dir;
        installNetwork(dir);
        auto now=clockNow();
        ApplicationController app(dir.path(),[&]{return now;});
        app.initialize();
        auto o=buy(app,path(mode=="refund"?52:1,"original"));
        auto r=change(o,50,mode=="duplicate"?"original":"new");
        ChangePreview p;
        QVERIFY(app.changes().previewChange(r,p).ok());
        QLockFile lock(StateDataStore(dir.path()).lockPath());
        if (mode=="locked") QVERIFY(lock.tryLock());
        if (mode=="seat") p.proposal.newLegs.first().seatIDs.first()="leaf";
        if (mode=="digest") fixture::write(dir,"state.json",fixture::read(dir,"state.json")+" ");
        if (mode=="expired") now=p.cutoff;
        if (mode=="departed") now=at(200);
        if (mode=="revision") buy(app,path(2,"other"));
        auto before=matrix(app.trainManager());
        auto bytes=fixture::read(dir,"state.json");
        ChangeRecord receipt;
        int calls=0;
        bool fail=mode=="payment" || mode=="refund";
        auto result=app.changes().changeOrder(r,p,receipt,[&](const SettlementResult &){++calls;return !fail;});
        QVERIFY(!result.ok());
        QCOMPARE(calls,int(fail));
        QVERIFY(receipt.changeID.isEmpty());
        QCOMPARE(fixture::read(dir,"state.json"),bytes);
        QCOMPARE(matrix(app.trainManager()),before);
        QVERIFY(app.changes().getChangeHistory(o.orderID).isEmpty());
        QCOMPARE(app.pendingCount(),0);
    }
};
QTEST_GUILESS_MAIN(ChangeTransactionTest)
#include "test_changetransaction.moc"
