// 固定描述与双编号查询，成功日志和变更共享版本，不复制乘客或手机号。
#include "WaitFixtures.h"
#include <QTest>
using namespace waitFixture;
class OperationLogTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip()
    {
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&]{ return time; });
        app.initialize();
        auto old = buy(app, request("old", 6));
        time = time.addSecs(1);
        auto w = join(app);
        time = time.addSecs(1);
        release(app, old);
        time = time.addSecs(1);
        QVERIFY(app.processWaitlist().ok());
        auto logs = app.logs({}, {}, false);
        QCOMPARE(logs.size(), 5);
        QCOMPARE(logs.first().operationType, OperationType::Booking);
        QCOMPARE(logs.last().operationType, OperationType::EventProcessed);
        QCOMPARE(logs.last().revision, logs[3].revision);
        QCOMPARE(app.logs({}, w.waitID).size(), 2);
        QCOMPARE(app.logs({}, old.orderID).size(), 3);
        QCOMPARE(app.logs(OperationType::Refund).size(), 1);
        QCOMPARE(app.logs(OperationType::Fulfilled, w.waitID).first().orderID, logs[3].orderID);
        QVERIFY(app.logs({}, old.phoneNumber).isEmpty());
        QSet<QString> ids;
        for (const auto &log : logs) {
            QVERIFY(log.success);
            ids.insert(log.logID);
        }
        QCOMPARE(ids.size(), logs.size());
        auto bytes = QJsonDocument(state(dir)["operationLogs"].toArray()).toJson();
        QVERIFY(!bytes.contains(w.phoneNumber.toUtf8()));
        QVERIFY(!bytes.contains(w.passengerNames.first().toUtf8()));
        QVERIFY(!bytes.contains("idempotencyKey"));
        ApplicationController next(dir.path(), [&]{ return time; });
        next.initialize();
        QCOMPARE(next.logs().size(), logs.size());
        QCOMPARE(next.logs().first().operationTime, time);
        QCOMPARE(next.logs({}, {}, false).first().logID, logs.first().logID);
    }

    void failureNotSuccess()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        buy(app, request("all", 6));
        auto w = join(app);
        Order order;
        QVERIFY(!app.bookings().createBooking(request("more"), order).ok());
        QVERIFY(!app.waitlist().cancelWaitOrder(w.waitID, "incorrect").ok());
        QVERIFY(app.processWaitlist(true).ok());
        QCOMPARE(app.logs().size(), 3);
        QVERIFY(!app.logs(OperationType::Skipped).first().success);
        QVERIFY(app.logs(OperationType::Fulfilled).isEmpty());
    }
};
QTEST_GUILESS_MAIN(OperationLogTest)
#include "test_operationlog.moc"
