// 完整时刻比较，包含毫秒边界、次日和时区。
#include "services/DeadlineService.h"
#include <QTest>
using namespace rail;
class DeadlineTest : public QObject {
    Q_OBJECT
private slots:
    void earlierLimit_data()
    {
        QTest::addColumn<int>("tripMinutes");
        QTest::addColumn<int>("limit");
        QTest::newRow("max-wait") << 180 << 120;
        QTest::newRow("cutoff") << 80 << 50;
        QTest::newRow("equal") << 150 << 120;
        QTest::newRow("closed") << 30 << 0;
        QTest::newRow("past") << 20 << 0;
    }
    void earlierLimit()
    {
        QFETCH(int, tripMinutes);
        QFETCH(int, limit);
        const auto now = QDateTime::fromString("2026-12-20T23:45:00+08:00", Qt::ISODate);
        QDateTime deadline;
        auto result = DeadlineService::calculateDeadline(now, now.addSecs(tripMinutes * 60).toUTC(), {}, deadline);
        QCOMPARE(result.ok(), limit > 0);
        if (!limit) return;
        QCOMPARE(deadline, now.addSecs(limit * 60));
        WaitOrder order;
        order.deadline = deadline;
        QVERIFY(!DeadlineService::isExpired(order, deadline.addMSecs(-1)));
        QVERIFY(DeadlineService::isExpired(order, deadline));
        QVERIFY(DeadlineService::isExpired(order, deadline.addMSecs(1)));
    }
    void bulkExpire()
    {
        WaitlistManager manager;
        const auto time = QDateTime::fromMSecsSinceEpoch(2000);
        for (int i = 1; i <= 3; ++i) {
            WaitOrder w;
            w.sequenceNumber = i;
            w.waitID = QString::number(i);
            w.createTime = w.updatedAt = time.addSecs(-10);
            w.deadline = time.addMSecs(i - 2);
            QVERIFY(manager.addWaitOrder(w).ok());
        }
        QStringList expired;
        QVERIFY(DeadlineService::expireDueOrders(manager, time, expired).ok());
        QCOMPARE(expired, QStringList({"1","2"}));
        QCOMPARE(manager.getWaitingCount(), 1);
        QCOMPARE(manager.findWaitOrder("2")->status, WaitStatus::EXPIRED);
    }
};
QTEST_GUILESS_MAIN(DeadlineTest)
#include "test_deadline.moc"
