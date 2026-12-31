// 用真实成交创建各版输入，迁移前保留逐字节备份，失败不得降级为无历史。
#include "ChangeFixtures.h"
using namespace changeFixture;
class ChangeStateTest : public QObject {
    Q_OBJECT
private slots:
    void migration_data()
    {
        QTest::addColumn<int>("version");
        for (int i=1;i<=4;++i) QTest::addRow("v%d",i)<<i;
    }
    void migration()
    {
        QFETCH(int,version);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController first(dir.path(),clockNow);
        first.initialize();
        const auto o=buy(first,path(4,"original"));
        auto root=state(dir);
        if (version==1) root=refundFixture::legacy(dir);
        if (version==2) waitFixture::stripActivity(root);
        if (version==3) {
            auto entry=root["orders"].toArray().first().toObject();
            entry.remove("changeHistory");
            root["orders"]=QJsonArray{entry};
            root["schemaVersion"]=3;
        }
        QVERIFY(replace(dir,root));
        const auto bytes=fixture::read(dir,"state.json");
        ApplicationController app(dir.path(),clockNow);
        QVERIFY(app.reloadTrains().ok());
        const auto r=change(o,2);
        ChangePreview p;
        ChangeRecord c;
        QVERIFY(app.changes().previewChange(r,p).ok());
        auto status=app.changes().changeOrder(r,p,c);
        QVERIFY2(status.ok(),qPrintable(status.message));
        QCOMPARE(fixture::read(dir,"backup/state.json"),bytes);
        QCOMPARE(state(dir)["schemaVersion"].toInt(),4);
        QCOMPARE(state(dir)["nextOrderSequence"],root["nextOrderSequence"]);
        QCOMPARE(c.priceDifference,0);
        QCOMPARE(c.committedRevision,2);
        ApplicationController restored(dir.path(),clockNow);
        auto read=restored.reloadTrains();
        QVERIFY2(read.ok(),qPrintable(read.message));
        QCOMPARE(matrix(restored.trainManager()),matrix(app.trainManager()));
        QCOMPARE(restored.orderCount(),1u);
        QCOMPARE(restored.changes().getChangeHistory(o.orderID).size(),1);
        ChangeRecord again;
        QVERIFY(restored.changes().changeOrder(r,p,again).ok());
        QCOMPARE(again.changeID,c.changeID);
        QCOMPARE(restored.revision(),2);
        QVERIFY(restored.changes().previewChange(change(o,1),p).ok());
        QVERIFY(!restored.changes().changeOrder(change(o,1),p,again).ok());
    }
    void retiredTrain()
    {
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(1,"old"));
        auto r=change(o,3);
        ChangePreview p;
        ChangeRecord c;
        QVERIFY(app.changes().previewChange(r,p).ok());
        QVERIFY(app.changes().changeOrder(r,p,c).ok());
        auto runs=app.trainManager().getAllTrains();
        runs.removeFirst();
        for (auto &run:runs)
            for (auto &seat:run.seats) seat.occupiedByOrderID.clear();
        QVERIFY(JsonDataStore(dir.path()).saveTrains(runs).ok());
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(app.changes().getChangeHistory(o.orderID).first().previousSchedule.first().trainNumber,"G10");
        QVERIFY(app.processWaitlist().ok());
    }
    void damage_data()
    {
        QTest::addColumn<QString>("field");
        for (auto f:{"priceDifference","newLegs","previousLegs","changeID","committedRevision","settlementStatus","history","logs"})
            QTest::newRow(f)<<QString(f);
    }
    void damage()
    {
        QFETCH(QString,field);
        QTemporaryDir dir;
        installNetwork(dir);
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        auto o=buy(app,path(1,"original"));
        auto r=change(o,3);
        ChangePreview p;
        ChangeRecord c;
        QVERIFY(app.changes().previewChange(r,p).ok());
        QVERIFY(app.changes().changeOrder(r,p,c).ok());
        auto root=state(dir);
        auto item=root["orders"].toArray().first().toObject();
        auto rec=item["changeHistory"].toArray().first().toObject();
        if (field=="logs") root["operationLogs"]=QJsonArray{};
        else if (field=="history") item["changeHistory"]=QJsonArray{};
        else {
            rec[field]=0;
            item["changeHistory"]=QJsonArray{rec};
        }
        root["orders"]=QJsonArray{item};
        QVERIFY(replace(dir,root));
        auto old=matrix(app.trainManager());
        QVERIFY(!app.reloadTrains().ok());
        QCOMPARE(matrix(app.trainManager()),old);
    }
};
QTEST_GUILESS_MAIN(ChangeStateTest)
#include "test_changestate.moc"
