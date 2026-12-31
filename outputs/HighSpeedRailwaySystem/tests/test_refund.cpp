// 覆盖整单边界、历史、相邻区间、模拟时钟与只读预览。
#include "RefundFixtures.h"
#include <QTest>
#include <QLockFile>
#include <stdexcept>

using namespace refundFixture;

class RefundTest : public QObject {
    Q_OBJECT
private slots:
    void wholeOrder_data()
    {
        QTest::addColumn<int>("people");
        QTest::addColumn<bool>("multi");
        QTest::newRow("single-direct") << 1 << false;
        QTest::newRow("group-direct") << 3 << false;
        QTest::newRow("single-connection") << 1 << true;
        QTest::newRow("group-connection") << 2 << true;
    }

    void wholeOrder()
    {
        QFETCH(int, people);
        QFETCH(bool, multi);
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; });
        app.initialize();
        auto input = request("buy", people);
        if (multi) input.legs = connection().legs;
        const auto empty = matrix(app.trainManager());
        const auto original = buy(app, input);
        const auto bytes = fixture::read(dir, "state.json");
        const auto before = matrix(app.trainManager());
        time = time.addSecs(30);
        auto service = app.refunds();
        const auto query = refund(original);
        RefundPreview preview;
        QVERIFY(service.validateRefundRequest(query).ok());
        QVERIFY(service.previewRefund(query, preview).ok());
        QVERIFY(preview.eligible);
        QCOMPARE(preview.releasedCells, 3 * people);
        QCOMPARE(preview.original.status, OrderStatus::ACTIVE);
        QCOMPARE(preview.impacts.size(), original.legs.size());
        QCOMPARE(preview.refundAmount, people * 300);
        for (const auto &impact : preview.impacts) {
            QCOMPARE(impact.before.availableSeatCount, 6 - people);
            QCOMPARE(impact.after.availableSeatCount, 6);
        }
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        QVERIFY(!QFileInfo::exists(dir.filePath("backup/state.json")));
        QCOMPARE(app.revision(), 1);
        QVERIFY(!service.findRefundRecord(query.orderID, query.phoneNumber));
        RefundResult result;
        QVERIFY(service.refundOrder(query, result, &preview.confirmation).ok());
        QVERIFY(result.success && !result.duplicate);
        QCOMPARE(result.status.value(), OrderStatus::REFUNDED);
        QCOMPARE(result.record.refundAmount, original.totalAmount);
        QCOMPARE(result.record.refundedTicketCount, people);
        QCOMPARE(result.record.refundTime, time);
        QCOMPARE(matrix(app.trainManager()), empty);
        QCOMPARE(app.revision(), 2);
        QCOMPARE(app.orderCount(), 1u);
        QCOMPARE(state(dir)["nextOrderSequence"].toInteger(), 2);
        QCOMPARE(fixture::read(dir, "backup/state.json"), bytes);
        QCOMPARE(service.findRefundRecord(query.orderID, query.phoneNumber)->refundID, result.record.refundID);
        QVERIFY(!service.findRefundRecord(query.orderID, "13000000001"));
        const auto saved = app.bookings().findBooking(original.orderID).value();
        QCOMPARE(saved.passengerNames, original.passengerNames);
        QCOMPARE(saved.phoneNumber, original.phoneNumber);
        QCOMPARE(saved.createTime, original.createTime);
        QCOMPARE(saved.totalAmount, original.totalAmount);
        QCOMPARE(saved.idempotencyKey, original.idempotencyKey);
        QCOMPARE(saved.legs.size(), original.legs.size());
        for (int i = 0; i < saved.legs.size(); ++i) {
            QCOMPARE(saved.legs[i].seatIDs, original.legs[i].seatIDs);
            QCOMPARE(saved.legs[i].seatClass, original.legs[i].seatClass);
            QCOMPARE(saved.legs[i].runID, original.legs[i].runID);
            QCOMPARE(saved.legs[i].fromIndex, original.legs[i].fromIndex);
            QCOMPARE(saved.legs[i].toIndex, original.legs[i].toIndex);
            QCOMPARE(saved.legs[i].farePerTicket, original.legs[i].farePerTicket);
        }
        QCOMPARE(app.trainManager().removeTrain("run").code, Code::InUse);
        QCOMPARE(app.trainManager().updateTrain(inventoryFixture::run()).code, Code::InUse);
    }

    void reject_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"missing", "bad-id", "blank-key", "wrong-phone",
                                  "cancelled", "legacy-refunded", "clock-rollback", "purchase-key"})
            QTest::newRow(name) << QString(name);
    }

    void reject()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; });
        app.initialize();
        const auto order = buy(app);
        auto query = refund(order);
        RefundPreview preview;
        QVERIFY(app.refunds().previewRefund(query, preview).ok());
        if (kind == "missing") query.orderID = "unknown";
        if (kind == "bad-id") query.orderID.prepend(' ');
        if (kind == "blank-key") query.idempotencyKey = " ";
        if (kind == "purchase-key") query.idempotencyKey = order.idempotencyKey;
        if (kind == "wrong-phone") query.phoneNumber = "13999999999";
        if (kind == "clock-rollback") time = time.addMSecs(-1);
        if (kind == "cancelled" || kind == "legacy-refunded") {
            QVERIFY(replace(dir, legacy(dir, kind == "cancelled" ? "CANCELLED" : "REFUNDED")));
            QVERIFY(app.reloadTrains().ok());
        }
        const auto bytes = fixture::read(dir, "state.json");
        const auto before = matrix(app.trainManager());
        QVERIFY(!app.refunds().previewRefund(query, preview).ok());
        QVERIFY(!preview.eligible && !preview.reason.isEmpty() && preview.original.phoneNumber.isEmpty());
        RefundResult result;
        QVERIFY(!app.refunds().refundOrder(query, result).ok());
        QVERIFY(!result.success && !result.status && result.record.orderID.isEmpty());
        QVERIFY(!result.message.contains(order.phoneNumber));
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
    }

    void cutoff_data()
    {
        QTest::addColumn<int>("offset");
        QTest::newRow("before") << -1;
        QTest::newRow("exact") << 0;
        QTest::newRow("after") << 1;
    }

    void cutoff()
    {
        QFETCH(int, offset);
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; });
        app.initialize();
        auto input = connection();
        input.legs[0].fromIndex = 1;
        auto query = refund(buy(app, input));
        RefundPreview preview;
        QVERIFY(app.refunds().previewRefund(query, preview).ok());
        time = inventoryFixture::run().stations[1].departureTime.addMSecs(offset);
        RefundResult result;
        QCOMPARE(app.refunds().validateRefundRequest(query).ok(), offset < 0);
        QCOMPARE(app.refunds().refundOrder(query, result, &preview.confirmation).code,
                 offset < 0 ? Code::Success : Code::CutoffPassed);
        QCOMPARE(app.revision(), offset < 0 ? 2 : 1);
    }

    void adjacentOtherClassAndResale()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto first = request();
        first.legs[0].toIndex = 1;
        const auto original = buy(app, first);
        auto next = request("next");
        next.legs[0].fromIndex = 1;
        const auto adjacent = buy(app, next);
        QCOMPARE(original.legs[0].seatIDs, adjacent.legs[0].seatIDs);
        auto other = request("first");
        other.legs[0].preference.seatClass = SeatClass::First;
        const auto premium = buy(app, other);
        auto expected = matrix(app.trainManager());
        QCOMPARE(expected.first(), QStringList({original.orderID, adjacent.orderID, adjacent.orderID}));
        expected[0][0].clear();
        RefundResult result;
        QVERIFY(app.refunds().refundOrder(refund(original), result).ok());
        QCOMPARE(matrix(app.trainManager()), expected);
        QCOMPARE(expected[6], QStringList({premium.orderID, premium.orderID, premium.orderID}));
        first.idempotencyKey = "again";
        const auto sold = buy(app, first);
        QCOMPARE(sold.legs[0].seatIDs, original.legs[0].seatIDs);
        expected[0][0] = sold.orderID;
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(matrix(app.trainManager()), expected);
    }

    void lostOwnershipBlocksPreviewAndCommit()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto order = buy(app);
        const auto plan = inventoryFixture::plan(1, 2, order.legs.first().seatIDs);
        QVERIFY(SeatAllocator::releaseSeats(app.trainManager(), {plan}, order.orderID).ok());
        const auto changed = matrix(app.trainManager());
        RefundPreview preview;
        QCOMPARE(app.refunds().previewRefund(refund(order), preview).code, Code::SeatConflict);
        QVERIFY(!preview.eligible && preview.impacts.isEmpty());
        RefundResult result;
        QCOMPARE(app.refunds().refundOrder(refund(order), result).code, Code::StaleState);
        QCOMPARE(matrix(app.trainManager()), changed);
        QCOMPARE(app.revision(), 1);
    }

    void replayAfterDepartureAndResale()
    {
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; });
        app.initialize();
        const auto query = refund(buy(app));
        RefundResult first, replay;
        QVERIFY(app.refunds().refundOrder(query, first).ok());
        const auto resale = buy(app, request("resale"));
        const auto before = matrix(app.trainManager());
        QCOMPARE(before[0][0], resale.orderID);
        time = time.addDays(5);
        QVERIFY(app.refunds().refundOrder(query, replay).ok());
        QVERIFY(replay.duplicate);
        QCOMPARE(first.record.refundID, replay.record.refundID);
        QCOMPARE(first.record.refundTime, replay.record.refundTime);
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.revision(), 3);
    }

    void eventOnlyAfterPublication()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto order = buy(app, connection());
        int calls = 0;
        app.setInventoryChangeListener([&](const InventoryChangeEvent &event) {
            ++calls;
            QLockFile lock(StateDataStore(dir.path()).lockPath());
            QVERIFY(lock.tryLock());
            QCOMPARE(app.bookings().findBooking(order.orderID)->status, OrderStatus::REFUNDED);
            QCOMPARE(state(dir)["revision"].toInteger(), event.revision);
            QCOMPARE(event.revision, 2);
            QCOMPARE(event.type, InventoryChangeEvent::Type::WholeOrderRefund);
            QCOMPARE(event.orderID, order.orderID);
            QCOMPARE(event.committedAt, now());
            QCOMPARE(event.intervals.size(), 2);
            for (int i = 0; i < 2; ++i) {
                QCOMPARE(event.intervals[i].runID, order.legs[i].runID);
                QCOMPARE(event.intervals[i].fromIndex, order.legs[i].fromIndex);
                QCOMPARE(event.intervals[i].toIndex, order.legs[i].toIndex);
                QCOMPARE(event.intervals[i].seatClass, order.legs[i].seatClass);
                QCOMPARE(event.intervals[i].seatIDs, order.legs[i].seatIDs);
            }
        });
        RefundResult result;
        QVERIFY(app.refunds().validateRefundRequest(refund(order)).ok());
        QCOMPARE(calls, 0);
        QVERIFY(app.refunds().refundOrder(refund(order), result).ok());
        const auto id = result.record.refundID;
        QVERIFY(app.refunds().refundOrder(refund(order), result).ok());
        QVERIFY(result.duplicate);
        QCOMPARE(result.record.refundID, id);
        QCOMPARE(calls, 1);
    }

    void notificationFailureIsNotRollback()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto order = buy(app);
        app.setInventoryChangeListener([](const auto &) { throw std::runtime_error("listener"); });
        RefundResult result;
        QVERIFY(app.refunds().refundOrder(refund(order), result).ok());
        QVERIFY(result.success && result.message.contains("通知"));
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(app.bookings().findBooking(order.orderID)->status, OrderStatus::REFUNDED);
    }
};
QTEST_GUILESS_MAIN(RefundTest)
#include "test_refund.moc"
