// 验证运行实例唯一性、日期匹配、更新和删除，不使用实际数据文件。
#include "managers/TrainManager.h"
#include "managers/OrderManager.h"
#include "models/WaitOrder.h"
#include "structures/LinkedQueue.h"

#include <QTest>

using namespace rail;

namespace {

using Code = ServiceResult::Code;

Train makeTrain(const QString &runID, const QString &number = "G1", int day = 1)
{
    Train train;
    train.runID = runID;
    train.trainNumber = number;
    train.serviceDate = QDate(2026, 1, day);
    return train;
}

} // namespace

class TrainManagerTest : public QObject {
    Q_OBJECT

private slots:
    void addAndFindByRun()
    {
        TrainManager manager;
        QCOMPARE(manager.getTrainCount(), 0u);
        QVERIFY(!manager.findTrain("run-1"));
        QVERIFY(manager.addTrain(makeTrain("run-1")).ok());
        const auto result = manager.findTrain("run-1");
        QVERIFY(result);
        QCOMPARE(result->trainNumber, QString("G1"));
        QCOMPARE(manager.getTrainCount(), 1u);
    }

    void rejectDuplicateAndEmptyID()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeTrain("run-1")).ok());
        const auto duplicate = manager.addTrain(makeTrain("run-1", "G2", 2));
        QCOMPARE(duplicate.code, Code::DuplicateID);
        QVERIFY(!duplicate.message.isEmpty());
        QCOMPARE(manager.addTrain(makeTrain("  ")).code, Code::InvalidID);
        QCOMPARE(manager.updateTrain(makeTrain("")).code, Code::InvalidID);
        QCOMPARE(manager.removeTrain("").code, Code::InvalidID);
        QCOMPARE(manager.getTrainCount(), 1u);
        QCOMPARE(manager.getAllTrains().first().trainNumber, QString("G1"));
    }

    void findByNumberAndServiceDate()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeTrain("one")).ok());
        QVERIFY(manager.addTrain(makeTrain("two", "G1", 2)).ok());
        QVERIFY(manager.addTrain(makeTrain("three", "G2", 1)).ok());
        QVERIFY(manager.addTrain(makeTrain("four")).ok());
        const auto matches = manager.findTrainByNumber("G1", QDate(2026, 1, 1));
        QCOMPARE(matches.size(), 2);
        QCOMPARE(matches.first().runID, QString("one"));
        QCOMPARE(matches.last().runID, QString("four"));
        QCOMPARE(manager.findTrainByNumber("G1", QDate(2026, 1, 2)).size(), 1);
        QVERIFY(manager.findTrainByNumber("G2", QDate(2026, 1, 2)).isEmpty());
        QVERIFY(manager.findTrainByNumber("G1", QDate()).isEmpty());
    }

    void removeAndReinsert()
    {
        TrainManager manager;
        for (const QString id : {"one", "two", "three"})
            QVERIFY(manager.addTrain(makeTrain(id)).ok());
        QVERIFY(manager.removeTrain("two").ok());
        const auto missing = manager.removeTrain("two");
        QCOMPARE(missing.code, Code::NotFound);
        QVERIFY(!missing.message.isEmpty());
        QVERIFY(!manager.findTrain("two"));
        QCOMPARE(manager.getTrainCount(), 2u);
        QVERIFY(manager.removeTrain("three").ok());
        QVERIFY(manager.removeTrain("one").ok());
        QCOMPARE(manager.getTrainCount(), 0u);
        QVERIFY(manager.addTrain(makeTrain("two")).ok());
        QCOMPARE(manager.getAllTrains().first().runID, QString("two"));
    }

    void removalConsultsCurrentReferences()
    {
        QString referenced = "used";
        TrainManager manager([&](const QString &id) { return id == referenced; });
        QVERIFY(manager.addTrain(makeTrain("used")).ok());
        QVERIFY(manager.addTrain(makeTrain("free")).ok());
        QCOMPARE(manager.removeTrain("used").code, Code::InUse);
        QVERIFY(manager.findTrain("used"));
        QVERIFY(manager.removeTrain("free").ok());
        referenced.clear();
        QVERIFY(manager.removeTrain("used").ok());
        QCOMPARE(manager.getTrainCount(), 0u);
    }

    void referencedRunsStayIntact()
    {
        // 只在测试内组装引用来源，验证回调能读取当前记录，不执行任何票务交易。
        OrderManager orders;
        Order order;
        order.orderID = "order";
        order.legs = {{"run-A", 0, 1, {}, 0}};
        QVERIFY(orders.addOrder(order).ok());

        LinkedQueue<WaitOrder> waiting;
        WaitOrder request;
        request.waitID = "request";
        request.requestedLegs.resize(1);
        request.requestedLegs.first().trainRunID = "run-B";
        waiting.enqueue(request);

        TrainManager trains([&](const QString &runID) {
            for (const auto &record : orders.getAllOrders()) {
                if (record.status != OrderStatus::ACTIVE)
                    continue;
                for (const auto &leg : record.legs) {
                    if (leg.runID == runID)
                        return true;
                }
            }
            bool referenced = false;
            waiting.forEach([&](const WaitOrder &entry) {
                for (const auto &leg : entry.requestedLegs)
                    referenced |= entry.status == WaitStatus::WAITING && leg.trainRunID == runID;
            });
            return referenced;
        });

        QVERIFY(trains.addTrain(makeTrain("run-A")).ok());
        QVERIFY(trains.addTrain(makeTrain("run-B")).ok());
        QCOMPARE(trains.removeTrain("run-A").code, Code::InUse);
        QCOMPARE(trains.removeTrain("run-B").code, Code::InUse);
        QCOMPARE(trains.getTrainCount(), 2u);
        QVERIFY(waiting.removeByID("request", &WaitOrder::waitID));
        QVERIFY(trains.removeTrain("run-B").ok());
        QCOMPARE(trains.removeTrain("run-A").code, Code::InUse);
    }

    void updateInPlace()
    {
        TrainManager manager;
        for (const QString id : {"one", "two", "three"})
            QVERIFY(manager.addTrain(makeTrain(id)).ok());
        QCOMPARE(manager.updateTrain(makeTrain("absent")).code, Code::NotFound);
        QVERIFY(manager.updateTrain(makeTrain("two", "G8", 2)).ok());
        const auto all = manager.getAllTrains();
        QCOMPARE(all.size(), 3);
        QCOMPARE(all[0].runID, QString("one"));
        QCOMPARE(all[1].runID, QString("two"));
        QCOMPARE(all[1].trainNumber, QString("G8"));
        QCOMPARE(all[2].runID, QString("three"));
        QCOMPARE(manager.findTrainByNumber("G1", QDate(2026, 1, 1)).size(), 2);
        QCOMPARE(manager.findTrainByNumber("G8", QDate(2026, 1, 2)).size(), 1);
    }

    void resultsAreSnapshots()
    {
        TrainManager manager;
        auto input = makeTrain("one");
        input.stations.resize(1);
        input.stations.first().stationName = "起点";
        QVERIFY(manager.addTrain(input).ok());
        input.stations.clear();
        auto found = manager.findTrain("one");
        QVERIFY(found);
        found->runID = "renamed";
        found->stations.clear();
        auto all = manager.getAllTrains();
        all.first().stations.first().stationName = "修改副本";
        QVERIFY(!manager.findTrain("renamed"));
        QCOMPARE(manager.getAllTrains().first().stations.first().stationName, QString("起点"));
    }
};

QTEST_APPLESS_MAIN(TrainManagerTest)
#include "test_trainmanager.moc"
