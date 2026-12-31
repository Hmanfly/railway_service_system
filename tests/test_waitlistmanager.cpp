// 只使用内存，检验真正的队首、队尾、中间摘链及活动与历史隔离。
#include "managers/WaitlistManager.h"
#include <QTest>
using namespace rail;
namespace {
WaitOrder row(int n)
{
    WaitOrder w;
    w.waitID = QString("W%1").arg(n);
    w.sequenceNumber = n;
    w.phoneNumber = "13000000000";
    w.updatedAt = w.createTime = QDateTime::fromMSecsSinceEpoch(1000);
    w.deadline = w.createTime.addSecs(100);
    return w;
}
}
class WaitlistManagerTest : public QObject {
    Q_OBJECT
private slots:
    void empty()
    {
        WaitlistManager manager;
        QVERIFY(manager.getWaitingOrders().isEmpty());
        QCOMPARE(manager.getQueuePosition("x"), 0);
        QVERIFY(!manager.cancelWaitOrder("x", row(1).createTime).ok());
    }
    void unlink_data()
    {
        QTest::addColumn<int>("index");
        QTest::newRow("front") << 1;
        QTest::newRow("middle") << 2;
        QTest::newRow("rear") << 3;
    }
    void unlink()
    {
        QFETCH(int, index);
        WaitlistManager manager;
        for (int i = 1; i <= 3; ++i) QVERIFY(manager.addWaitOrder(row(i)).ok());
        const auto item = row(index);
        QVERIFY(manager.cancelWaitOrder(item.waitID, item.createTime).ok());
        QVERIFY(!manager.markFulfilled(item.waitID, item.createTime, "o").ok());
        QCOMPARE(manager.getQueuePosition(item.waitID), 0);
        QVERIFY(manager.addWaitOrder(row(4)).ok());
        QCOMPARE(manager.getHistoryOrders().first().sequenceNumber, index);
        QCOMPARE(manager.findByPhone(item.phoneNumber).size(), 4);
        QCOMPARE(manager.getQueuePosition("W4"), 3);
        int n = 0;
        for (const auto &w : manager.getWaitingOrders()) {
            ++n;
            if (n == index) ++n;
            QCOMPARE(w.sequenceNumber, n);
        }
    }
    void restoreAndFulfill()
    {
        WaitlistManager manager;
        QVERIFY(manager.restore({row(3), row(1), row(2)}, 4).ok());
        QCOMPARE(manager.getWaitingOrders().first().waitID, "W1");
        QVERIFY(manager.markFulfilled("W2", row(2).createTime, "order").ok());
        QCOMPARE(manager.getHistoryOrders()[0].fulfilledOrderID, "order");
        QCOMPARE(manager.getQueuePosition("W3"), 2);
        QVERIFY(manager.restore(manager.getAllOrders(), 4).ok());
        QCOMPARE(manager.getWaitingCount(), 2);
        QCOMPARE(manager.getNextSequenceNumber(), 4);
    }
    void rejectsCorruption()
    {
        WaitlistManager manager;
        QVERIFY(manager.addWaitOrder(row(1)).ok());
        auto other = row(2);
        other.sequenceNumber = 1;
        QVERIFY(!manager.restore({row(1),other}, 3).ok());
        other = row(2);
        other.waitID = "W1";
        QVERIFY(!manager.addWaitOrder(other).ok());
        QVERIFY(!manager.restore({row(1),other}, 3).ok());
        QVERIFY(!manager.restore({row(2)}, 2).ok());
        QCOMPARE(manager.getWaitingCount(), 1);
    }
};
QTEST_GUILESS_MAIN(WaitlistManagerTest)
#include "test_waitlistmanager.moc"
