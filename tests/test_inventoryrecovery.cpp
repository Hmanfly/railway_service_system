// 重放有效订单，覆盖跨运行实例的衔接、重复编号、历史状态以及失败时的逐格不变性。
#include "InventoryFixtures.h"
#include "managers/OrderManager.h"
#include "services/InventoryRecoveryService.h"
#include <QTest>

using namespace inventoryFixture;
using Recovery = InventoryRecoveryService;
using Code = ServiceResult::Code;

class RecoveryTest : public QObject {
    Q_OBJECT

private slots:
    void emptyOrdersResetOnlyOccupancy()
    {
        TrainManager manager;
        auto input = run();
        input.seats.first().occupiedByOrderID = {"old"};
        QVERIFY(manager.addTrain(input).ok());
        QVERIFY(Recovery::recover(manager, {}).ok());
        const auto restored = manager.findTrain("run").value();
        QCOMPARE(restored.seats.first().seatID, QString("solo"));
        QCOMPARE(restored.seats.first().occupiedByOrderID, QStringList({"", "", ""}));
    }

    void restoreFromOrderManager()
    {
        TrainManager manager;
        OrderManager orders;
        QVERIFY(manager.addTrain(run()).ok());
        QVERIFY(orders.addOrder(order("group", 0, 2, {"solo", "ocean"})).ok());
        QVERIFY(Recovery::recover(manager, orders.getAllOrders()).ok());
        QCOMPARE(matrix(manager)[0], QStringList({"group", "group", ""}));
        QCOMPARE(matrix(manager)[3], QStringList({"group", "group", ""}));
        QVERIFY(orders.addOrder(order("another", 2, 3)).ok());
        QVERIFY(orders.addOrder(order("vip", 0, 3, {"business"})).ok());
        QVERIFY(Recovery::recover(manager, orders.getAllOrders()).ok());
        const auto restored = matrix(manager);
        QCOMPARE(restored[0], QStringList({"group", "group", "another"}));
        QCOMPARE(restored.last(), QStringList({"vip", "vip", "vip"}));
        QVERIFY(Recovery::recover(manager, orders.getAllOrders()).ok());
        QCOMPARE(matrix(manager), restored);
    }

    void inactiveOrdersNeverOccupy()
    {
        auto refunded = order("refunded", 0, 3);
        auto cancelled = order("cancelled", 0, 3);
        refunded.status = OrderStatus::REFUNDED;
        cancelled.status = OrderStatus::CANCELLED;
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        QVERIFY(Recovery::recover(manager, {refunded, order("live", 1, 2), cancelled}).ok());
        QCOMPARE(matrix(manager)[0], QStringList({"", "live", ""}));
    }

    void multipleLegsPreserveUsageCheck()
    {
        TrainManager manager([](const QString &id) { return id == "next"; });
        QVERIFY(manager.addTrain(run()).ok());
        QVERIFY(manager.addTrain(run("next")).ok());
        auto trip = order("multi", 0, 2);
        trip.legs.append({"next", 2, 3, {"first"}, 200, SeatClass::First});
        trip.expectedLegCount = 2;
        trip.totalAmount = 300;
        QVERIFY(Recovery::recover(manager, {trip}).ok());
        QCOMPARE(manager.findTrain("run")->seats[0].occupiedByOrderID, QStringList({"multi", "multi", ""}));
        QCOMPARE(manager.findTrain("next")->seats[6].occupiedByOrderID, QStringList({"", "", "multi"}));
        QVERIFY(Recovery::recover(manager, {}).ok());
        QCOMPARE(manager.removeTrain("next").code, Code::InUse);
    }

    void invalidConnectionTimeKeepsBothRuns()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        auto other = run("next");
        other.stations[2].departureTime = other.stations[2].arrivalTime.addSecs(-600);
        QVERIFY(manager.addTrain(other).ok());
        auto trip = order("multi", 0, 2);
        trip.legs.append({"next", 2, 3, {"first"}, 200, SeatClass::First});
        trip.expectedLegCount = 2;
        trip.totalAmount = 300;
        const auto before = matrix(manager);
        QCOMPARE(Recovery::recover(manager, {trip}).code, Code::InvalidData);
        QCOMPARE(matrix(manager), before);
    }

    void rejectCorruptOrders_data()
    {
        QTest::addColumn<Order>("bad");
        QTest::addColumn<int>("reason");
        const auto test = [](const char *name, const Order &item, Code reason) {
            QTest::newRow(name) << item << static_cast<int>(reason);
        };
        test("overlap", order("conflict", 1, 3), Code::SeatConflict);
        test("duplicate-id", order("one", 2, 3), Code::DuplicateID);
        test("no-id", order(" ", 2, 3), Code::InvalidID);
        test("missing-seat", order("bad", 2, 3, {"unknown"}), Code::NotFound);
        test("missing-second-seat", order("bad", 2, 3, {"solo", "unknown"}), Code::NotFound);
        test("duplicate-seat", order("bad", 2, 3, {"solo", "solo"}), Code::InvalidID);
        test("mixed-class", order("bad", 2, 3, {"solo", "first"}), Code::InvalidData);
        test("past-end", order("bad", 2, 4), Code::InvalidInterval);
        test("reverse", order("bad", 3, 2), Code::InvalidInterval);
        auto broken = order("bad", 2, 3);
        broken.legs[0].runID = "missing";
        test("unknown-run", broken, Code::NotFound);
        broken.legs.clear();
        test("missing-legs", broken, Code::InvalidData);
        broken = order("bad", 2, 3);
        broken.ticketCount = 2;
        test("wrong-count", broken, Code::InvalidData);
        broken.ticketCount = 0;
        test("zero-count", broken, Code::InvalidData);
        broken = order("bad", 0, 1, {"ocean"});
        broken.expectedLegCount = 2;
        broken.totalAmount = 200;
        broken.legs.append({"next", 1, 3, {}, 100});
        test("incomplete-leg", broken, Code::InvalidData);
        broken.legs.last() = {"next", 2, 3, {"solo"}, 100};
        test("station-gap", broken, Code::InvalidData);
        broken.legs.last() = {"missing", 1, 3, {"solo"}, 100};
        test("missing-last-run", broken, Code::NotFound);
    }

    void rejectCorruptOrders()
    {
        QFETCH(Order, bad);
        QFETCH(int, reason);
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        QVERIFY(manager.addTrain(run("next")).ok());
        QVERIFY(Recovery::recover(manager, {order("existing", 0, 3, {"leaf"})}).ok());
        const auto before = matrix(manager);
        const auto result = Recovery::recover(manager, {order("one", 0, 2), bad});
        QCOMPARE(static_cast<int>(result.code), reason);
        QVERIFY(!result.message.isEmpty());
        QCOMPARE(matrix(manager), before);
    }
};

QTEST_APPLESS_MAIN(RecoveryTest)
#include "test_inventoryrecovery.moc"
