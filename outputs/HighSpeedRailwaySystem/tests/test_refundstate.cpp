// 验证状态文件迁移、备份版本和退款记录的跨字段约束。
#include "RefundFixtures.h"
#include <QTest>

using namespace refundFixture;
class RefundStateTest : public QObject {
    Q_OBJECT
private slots:
    void migration_data()
    {
        QTest::addColumn<QString>("status");
        for (const char *name : {"ACTIVE", "CANCELLED", "REFUNDED"})
            QTest::newRow(name) << QString(name);
    }

    void migration()
    {
        QFETCH(QString, status);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto original = buy(app, connection());
        QVERIFY(replace(dir, legacy(dir, status)));
        const auto raw = fixture::read(dir, "state.json");
        ApplicationController upgrade(dir.path(), now);
        upgrade.initialize();
        QVERIFY(upgrade.trainStatus().ok() && upgrade.trainStatus().message.contains("v1"));
        QCOMPARE(fixture::read(dir, "state.json"), raw);
        const auto saved = upgrade.bookings().findBooking(original.orderID).value();
        QCOMPARE(saved.totalAmount, original.totalAmount);
        QCOMPARE(saved.passengerNames, original.passengerNames);
        QCOMPARE(saved.legacyRefund, status == "REFUNDED");
        QVERIFY(!saved.refund);
        if (status == "ACTIVE") {
            RefundResult result;
            QVERIFY(upgrade.refunds().refundOrder(refund(saved), result).ok());
        } else {
            buy(upgrade);
        }
        QCOMPARE(fixture::read(dir, "backup/state.json"), raw);
        QCOMPARE(state(dir)["schemaVersion"].toInt(), 4);
        QVERIFY(upgrade.reloadTrains().ok());
        auto history = upgrade.bookings().findBooking(original.orderID).value();
        QCOMPARE(history.legacyRefund, status == "REFUNDED");
        QCOMPARE(history.refund.has_value(), status == "ACTIVE");
        QCOMPARE(history.legs.size(), 2);
        QCOMPARE(history.totalAmount, original.totalAmount);
        QCOMPARE(history.legs[1].seatIDs, original.legs[1].seatIDs);
        QCOMPARE(history.idempotencyKey, original.idempotencyKey);
    }

    void restoreBackupShowsBothVersions()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto order = buy(app, connection());
        RefundResult result;
        QVERIFY(app.refunds().refundOrder(refund(order), result).ok());
        buy(app);
        QVERIFY(QFile::remove(dir.filePath("state.json")));
        ApplicationController restored(dir.path(), now);
        restored.initialize();
        QVERIFY(restored.trainStatus().ok());
        QVERIFY(restored.trainStatus().message.contains("版本 2"));
        QVERIFY(restored.trainStatus().message.contains("v4"));
        QCOMPARE(restored.revision(), 3); // 备份版本 2 的待处理事件已确认。
        QCOMPARE(restored.bookings().findBooking(order.orderID)->refund->refundID, result.record.refundID);
    }

    void corrupt_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"missing", "null", "wrong-type", "active", "cancelled",
             "wrong-order", "duplicate-id", "duplicate-key", "purchase-key", "blank-id", "empty-key",
             "negative", "fraction", "amount", "count", "early", "departure", "no-offset", "updated",
             "unknown-field", "legacy-active", "future", "v1-extra"})
            QTest::newRow(name) << QString(name);
    }

    void corrupt()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto first = buy(app);
        const auto second = buy(app, request("second"));
        RefundResult result;
        QVERIFY(app.refunds().refundOrder(refund(first), result).ok());
        QVERIFY(app.refunds().refundOrder(refund(second, "refund-two"), result).ok());
        auto root = state(dir);
        auto orders = root["orders"].toArray();
        auto entry = orders[0].toObject();
        auto record = entry["refund"].toObject();
        if (kind == "wrong-order") record["orderID"] = second.orderID;
        if (kind == "duplicate-id") record["refundID"] = result.record.refundID;
        if (kind == "duplicate-key") record["idempotencyKey"] = result.record.idempotencyKey;
        if (kind == "purchase-key") record["idempotencyKey"] = second.idempotencyKey;
        if (kind == "blank-id") record["refundID"] = " ";
        if (kind == "empty-key") record["idempotencyKey"] = "";
        if (kind == "negative") record["refundAmount"] = -1;
        if (kind == "fraction") record["refundAmount"] = 123.5;
        if (kind == "amount") record["refundAmount"] = 1;
        if (kind == "count") record["refundedTicketCount"] = 2;
        if (kind == "early" || kind == "departure") {
            const auto time = kind == "early" ? now().addSecs(-1) : inventoryFixture::run().stations[0].departureTime;
            record["refundTime"] = time.toString(Qt::ISODateWithMs);
            entry["updatedAt"] = record["refundTime"];
            if (kind == "departure") root["updatedAt"] = record["refundTime"];
        }
        if (kind == "no-offset") record["refundTime"] = "2026-12-18T10:11:12";
        if (kind == "updated") record["refundTime"] = now().addSecs(1).toString(Qt::ISODate);
        if (kind == "unknown-field") record["fee"] = 2;
        entry["refund"] = record;
        if (kind == "missing") entry.remove("refund");
        if (kind == "null") entry["refund"] = QJsonValue::Null;
        if (kind == "wrong-type") entry["refund"] = 0;
        if (kind == "cancelled") entry["status"] = "CANCELLED";
        if (kind == "active" || kind == "legacy-active") entry["status"] = "ACTIVE";
        if (kind == "legacy-active") entry["refund"] = "legacy-v1";
        if (kind == "future") root["schemaVersion"] = 5;
        if (kind == "v1-extra") root["schemaVersion"] = 1;
        orders[0] = entry;
        root["orders"] = orders;
        QVERIFY(replace(dir, root));
        const auto bytes = fixture::read(dir, "state.json");
        const auto before = matrix(app.trainManager());
        QVERIFY(!app.reloadTrains().ok());
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.revision(), 4);
        QVERIFY(!app.refunds().refundOrder(refund(first), result).ok());
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
    }
};
QTEST_GUILESS_MAIN(RefundStateTest)
#include "test_refundstate.moc"
