// 验证正式订单的唯一性、多笔查询、更新与历史记录保留。
#include "managers/OrderManager.h"

#include <QTest>

using namespace rail;

namespace {

using Code = ServiceResult::Code;

Order makeOrder(const QString &orderID, const QString &phone = "phone-A")
{
    Order order;
    order.orderID = orderID;
    order.phoneNumber = phone;
    order.ticketCount = 1;
    return order;
}

} // namespace

class OrderManagerTest : public QObject {
    Q_OBJECT

private slots:
    void addAndFind()
    {
        OrderManager manager;
        QCOMPARE(manager.getOrderCount(), 0u);
        QVERIFY(manager.addOrder(makeOrder("one")).ok());
        const auto found = manager.findOrder("one");
        QVERIFY(found);
        QCOMPARE(found->phoneNumber, QString("phone-A"));
        QCOMPARE(found->orderID, QString("one"));
        QCOMPARE(manager.getOrderCount(), 1u);
    }

    void duplicateNeverOverwrites()
    {
        OrderManager manager;
        QVERIFY(manager.addOrder(makeOrder("one")).ok());
        const auto duplicate = manager.addOrder(makeOrder("one", "phone-B"));
        QCOMPARE(duplicate.code, Code::DuplicateID);
        QVERIFY(!duplicate.message.isEmpty());
        QCOMPARE(manager.getOrderCount(), 1u);
        QCOMPARE(manager.getAllOrders().first().phoneNumber, QString("phone-A"));
    }

    void rejectBlankID()
    {
        OrderManager manager;
        QCOMPARE(manager.addOrder(makeOrder("")).code, Code::InvalidID);
        QCOMPARE(manager.addOrder(makeOrder("   ")).code, Code::InvalidID);
        QCOMPARE(manager.updateOrder(makeOrder("")).code, Code::InvalidID);
        QVERIFY(manager.getAllOrders().isEmpty());
    }

    void missingOrder()
    {
        OrderManager manager;
        QVERIFY(!manager.findOrder("missing"));
        QVERIFY(manager.addOrder(makeOrder("one")).ok());
        QVERIFY(!manager.findOrder("missing"));
        QVERIFY(manager.findByPhone("phone-B").isEmpty());
        QVERIFY(manager.findByPhone("").isEmpty());
        const auto result = manager.updateOrder(makeOrder("missing"));
        QCOMPARE(result.code, Code::NotFound);
        QVERIFY(!result.message.isEmpty());
        QCOMPARE(manager.getOrderCount(), 1u);
    }

    void multipleOrdersForSamePhone()
    {
        OrderManager manager;
        QVERIFY(manager.addOrder(makeOrder("first")).ok());
        QVERIFY(manager.addOrder(makeOrder("other", "phone-B")).ok());
        QVERIFY(manager.addOrder(makeOrder("last")).ok());
        const auto found = manager.findByPhone("phone-A");
        QCOMPARE(found.size(), 2);
        QCOMPARE(found.first().orderID, QString("first"));
        QCOMPARE(found.last().orderID, QString("last"));
        QCOMPARE(manager.findByPhone("phone-B").size(), 1);
    }

    void updateKeepsPositionAndCount()
    {
        OrderManager manager;
        for (const QString id : {"one", "two", "three"})
            QVERIFY(manager.addOrder(makeOrder(id)).ok());
        auto revised = makeOrder("two", "phone-B");
        revised.ticketCount = 3;
        QVERIFY(manager.updateOrder(revised).ok());
        QCOMPARE(manager.getOrderCount(), 3u);
        QVERIFY(manager.addOrder(makeOrder("four")).ok());
        const auto all = manager.getAllOrders();
        QCOMPARE(all.size(), 4);
        QCOMPARE(all[0].orderID, QString("one"));
        QCOMPARE(all[1].orderID, QString("two"));
        QCOMPARE(all[1].ticketCount, 3);
        QCOMPARE(all[2].orderID, QString("three"));
        QCOMPARE(all[3].orderID, QString("four"));
        QCOMPARE(manager.findByPhone("phone-A").size(), 3);
        QCOMPARE(manager.findByPhone("phone-B").size(), 1);
    }

    void statusChangeKeepsHistory()
    {
        OrderManager manager;
        auto order = makeOrder("one");
        order.changeHistory.resize(1);
        order.changeHistory.first().previousAmount = 8900;
        QVERIFY(manager.addOrder(order).ok());
        order.status = OrderStatus::REFUNDED;
        QVERIFY(manager.updateOrder(order).ok());
        const auto found = manager.findOrder("one");
        QVERIFY(found);
        QCOMPARE(found->status, OrderStatus::REFUNDED);
        QCOMPARE(found->changeHistory.size(), 1);
        QCOMPARE(found->changeHistory.first().previousAmount, 8900);
        QCOMPARE(manager.findByPhone(order.phoneNumber).size(), 1);
        QCOMPARE(manager.addOrder(makeOrder("one")).code, Code::DuplicateID);
        QCOMPARE(manager.getOrderCount(), 1u);
    }

    void resultsAreSnapshots()
    {
        OrderManager manager;
        auto input = makeOrder("one");
        input.legs = {{"run", 0, 2, {"seat"}, 700}};
        QVERIFY(manager.addOrder(input).ok());
        input.legs.clear();
        auto byID = manager.findOrder("one");
        QVERIFY(byID);
        byID->legs.clear();
        auto byPhone = manager.findByPhone("phone-A");
        byPhone.first().legs.first().seatIDs.clear();
        auto all = manager.getAllOrders();
        all.first().orderID = "changed";
        const auto readBack = manager.findOrder("one");
        QVERIFY(readBack);
        QCOMPARE(readBack->legs.size(), 1);
        QCOMPARE(readBack->legs.first().seatIDs, QVector<QString>({"seat"}));
        QVERIFY(!manager.findOrder("changed"));
    }
};

QTEST_APPLESS_MAIN(OrderManagerTest)
#include "test_ordermanager.moc"
