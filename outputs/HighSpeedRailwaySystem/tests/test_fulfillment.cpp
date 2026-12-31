// 逐格对照库存，验证整单分配、跳过、时间边界和启动恢复。
#include "WaitFixtures.h"
#include <QTest>
using namespace waitFixture;
class FulfillmentTest : public QObject {
    Q_OBJECT
private slots:
    void complete_data()
    {
        QTest::addColumn<int>("count");
        QTest::addColumn<bool>("multi");
        QTest::newRow("single") << 1 << false;
        QTest::newRow("group") << 3 << false;
        QTest::newRow("connection") << 1 << true;
        QTest::newRow("group-connection") << 3 << true;
    }
    void complete()
    {
        QFETCH(int, count);
        QFETCH(bool, multi);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto r = request("waiting", count);
        if (multi) r.legs = connection().legs;
        auto full = request("old", 6);
        full.legs = r.legs;
        const auto old = buy(app, full);
        const auto w = join(app, r);
        release(app, old);
        QVERIFY(app.processWaitlist().ok());
        const auto final = app.waitlist().findWaitOrder(w.waitID).value();
        QCOMPARE(final.status, WaitStatus::FULFILLED);
        const auto order = app.bookings().findBooking(final.fulfilledOrderID).value();
        QCOMPARE(order.status, OrderStatus::ACTIVE);
        QCOMPARE(order.passengerNames, r.passengerNames);
        QCOMPARE(order.legs.size(), r.legs.size());
        QCOMPARE(order.totalAmount, 300 * count);
        for (const auto &leg : order.legs) QCOMPARE(leg.seatIDs.size(), count);
        QVERIFY(!app.waitlist().cancelWaitOrder(w.waitID, w.phoneNumber).ok());
        const auto before = matrix(app.trainManager());
        const auto bytes = fixture::read(dir, "state.json");
        QVERIFY(app.processWaitlist(true).ok());
        ApplicationController next(dir.path(), now);
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        QCOMPARE(next.orderCount(), 2u);
        QCOMPARE(matrix(next.trainManager()), before);
        QCOMPARE(next.logs().size(), app.logs().size());
        QCOMPARE(next.waitlist().findWaitOrder(w.waitID)->fulfilledOrderID, order.orderID);
        QCOMPARE(next.bookings().findBooking(order.orderID)->legs.first().seatIDs, order.legs.first().seatIDs);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        release(next, order);
        QVERIFY(next.processWaitlist().ok());
        QCOMPARE(next.orderCount(), 2u);
    }

    void incompleteSecondLeg()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto r = request("other", 5);
        r.legs = {connection().legs.last()};
        const auto old = buy(app, r);
        auto w = join(app, connection());
        auto before = matrix(app.trainManager());
        QVERIFY(app.processWaitlist(true).ok());
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.orderCount(), 1u);
        QCOMPARE(state(dir)["nextOrderSequence"].toInt(), 2);
        QCOMPARE(app.lastScan().attempts.first().steps.size(), 2);
        QCOMPARE(app.waitlist().getWaitingList().first().bypassCount, 1);
        release(app, old);
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::FULFILLED);
    }

    void fairCompetition()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        buy(app, request("five", 5));
        auto old = buy(app, request("one"));
        auto first = join(app, request("first", 2));
        auto second = join(app, request("second"));
        auto third = join(app, request("third"));
        release(app, old);
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.orderCount(), 3u);
        QCOMPARE(app.lastScan().attempts.size(), 3);
        auto queue = app.waitlist().getWaitingList();
        QCOMPARE(queue.size(), 2);
        QCOMPARE(queue.first().sequenceNumber, first.sequenceNumber);
        QCOMPARE(queue.last().sequenceNumber, third.sequenceNumber);
        QCOMPARE(queue.first().bypassCount, 1);
        QCOMPARE(queue.last().attemptCount, 1);
        QCOMPARE(app.waitlist().history().first().waitID, second.waitID);
        QCOMPARE(app.logs(OperationType::Skipped).size(), 2);
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.waitlist().getWaitingList().first().attemptCount, 1);
    }

    void preferences_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"window","aisle","carriage","class","fallback"})
            QTest::newRow(name) << QString(name);
    }
    void preferences()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto full = buy(app, request("all", 6));
        auto r = request("me");
        auto &p = r.legs[0].preference;
        if (kind == "window") p.seatPosition = SeatPosition::Window;
        if (kind == "aisle") p.seatPosition = SeatPosition::Aisle;
        if (kind == "carriage") p.preferredCarriage = 2;
        if (kind == "fallback") { p.preferredCarriage = 8; p.allowFallback = true; }
        if (kind == "class") {
            p.seatClass = SeatClass::Business;
            auto other = r;
            other.idempotencyKey = "business";
            buy(app, other);
        }
        auto w = join(app, r);
        release(app, full);
        QVERIFY(app.processWaitlist().ok());
        const auto saved = app.waitlist().findWaitOrder(w.waitID).value();
        if (kind == "class") {
            QCOMPARE(saved.status, WaitStatus::WAITING);
            return;
        }
        const auto ticket = app.bookings().findBooking(saved.fulfilledOrderID).value();
        const auto seat = app.bookings().describe(ticket.legs.first()).seats.first();
        if (p.seatPosition) QCOMPARE(seat.position, *p.seatPosition);
        if (kind == "carriage") QCOMPARE(seat.carriage, 2);
        QCOMPARE(ticket.legs.first().seatClass, SeatClass::Second);
    }

    void expiry_data()
    {
        QTest::addColumn<int>("seconds");
        QTest::newRow("just-before") << 7199;
        QTest::newRow("exactly") << 7200;
        QTest::newRow("offline") << 7201;
    }
    void expiry()
    {
        QFETCH(int, seconds);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto w = pending(app);
        ApplicationController next(dir.path(), [seconds]{ return now().addSecs(seconds); });
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        auto saved = next.waitlist().findWaitOrder(w.waitID).value();
        QCOMPARE(saved.status, seconds >= 7200 ? WaitStatus::EXPIRED : WaitStatus::FULFILLED);
        QCOMPARE(next.orderCount(), seconds >= 7200 ? 1u : 2u);
        QCOMPARE(next.logs(OperationType::Expired).size(), int(seconds >= 7200));
    }

    void noEventStartup()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto w = pending(app);
        // 模拟上游遗漏唤醒。无需退票事件，启动扫描也能利用当前的真实库存。
        auto root = state(dir);
        root["pendingInventoryEvents"] = QJsonArray{};
        QVERIFY(replace(dir, root));
        ApplicationController next(dir.path(), now);
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        QCOMPARE(next.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::FULFILLED);
        QCOMPARE(next.logs(OperationType::EventProcessed).size(), 0);
        QCOMPARE(next.orderCount(), 2u);
    }

    void savedDeadlineAndShutdown()
    {
        QTemporaryDir dir;
        install(dir);
        auto time = inventoryFixture::run().stations.first().departureTime.addSecs(-3600);
        ApplicationController app(dir.path(), [&]{ return time; });
        app.initialize();
        buy(app, request("sold", 6));
        const auto w = join(app, connection());
        QCOMPARE(w.deadline, time.addSecs(1800));
        auto changed = app.settings();
        changed.maxWaitMinutes = 1;
        QVERIFY(app.saveSettings(changed).ok());
        auto before = matrix(app.trainManager());
        time = w.deadline;
        QCOMPARE(app.waitlist().cancelWaitOrder(w.waitID, w.phoneNumber).code, Code::CutoffPassed);
        ApplicationController next(dir.path(), [&]{ return time; });
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        QCOMPARE(next.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::EXPIRED);
        QCOMPARE(next.logs(OperationType::Expired).size(), 1);
        QCOMPARE(matrix(next.trainManager()), before);
        QCOMPARE(next.pendingCount(), 0);
    }

    void priceChanged()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto r = request("need");
        r.legs[0].preference.preferredCarriage = 8;
        const auto w = join(app, r);
        auto original = app.trainManager().getAllTrains();
        original[0].segmentFares[0][SeatClass::Second]++;
        QTemporaryDir source;
        QVERIFY(JsonDataStore(source.path()).saveTrains(original).ok());
        QVERIFY(fixture::write(dir, "trains.json", fixture::read(source, "trains.json")));
        ApplicationController next(dir.path(), now);
        next.initialize();
        QVERIFY(next.schedulerStatus().ok());
        QCOMPARE(next.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::FAILED);
        QCOMPARE(next.logs(OperationType::Failed).size(), 1);
        QCOMPARE(next.orderCount(), 0u);
    }
};
QTEST_GUILESS_MAIN(FulfillmentTest)
#include "test_fulfillment.moc"
